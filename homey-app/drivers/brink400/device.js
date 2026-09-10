'use strict';

const Homey = require('homey');
const { BrinkClient } = require('../../lib/BrinkClient');
const { targetForHost } = require('./targets');

// Eight fast values rotate every ten seconds. A single deliberately
// non-retried bus collision can therefore postpone one value by another full
// round; allow two missed rounds before marking the device unavailable.
const FAST_MAX_AGE_MS = 240000;
const COMMAND_TIMEOUT_MS = 5000;
const WRITE_REFRESH_TIMEOUT_MS = 8000;
const FAN_MODES = new Set(['holiday', 'reduced', 'normal', 'high']);
const BYPASS_STATES = new Set(['opening', 'closing', 'open', 'closed']);
const DEVICE_CAPABILITIES = [
  // Read-only sensorlaag, exact in de gewenste informatievolgorde.
  'brink_fan_mode_display',
  'brink_actual_inlet_flow',
  'measure_temperature.outside',
  'measure_temperature.inside',
  'brink_bypass_status',
  'brink_bypass_temperature_display',
  'brink_bypass_hysteresis_display',
  'alarm_filter',
  'brink_profile_1_display',
  'brink_profile_2_display',
  'brink_profile_3_display',
  'brink_switch_position',
  // Interne actuele modus voor Flowcompatibiliteit; bewust zonder UI.
  'brink_fan_mode',
  // Alleen expliciete knoppen mogen de ventilatiestand veranderen.
  'brink_set_mode_holiday',
  'brink_set_mode_reduced',
  'brink_set_mode_normal',
  'brink_set_mode_high',
  // Overige bedieningslaag; Homey zet sliders op het controlscherm.
  'brink_bypass_temperature',
  'brink_bypass_hysteresis',
  'brink_profile_1',
  'brink_profile_2',
  'brink_profile_3',
];

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

module.exports = class Brink400Device extends Homey.Device {
  async onInit() {
    this.stopped = false;
    this.writeInProgress = false;
    this.pollTimer = null;
    this.flowRefreshTimer = null;
    this.flowRefreshGeneration = 0;
    const host = this.getStoreValue('host');
    this.target = targetForHost(host);
    if (!this.target || this.getData().id !== this.target.id) {
      throw new Error('Onverwachte Brink-adapteridentiteit; 300/400-doel komt niet overeen.');
    }
    const token = this.getStoreValue('token');
    this.client = new BrinkClient({ host, token });

    if (this.getStoreValue('needsPairing')) {
      await this.client.pair(token);
      await this.setStoreValue('needsPairing', false);
    }

    await this.migrateDisplayCapabilities();

    await this.poll().catch(this.error);

    for (const mode of FAN_MODES) {
      this.registerCapabilityListener(`brink_set_mode_${mode}`, () => this.setFanMode(mode));
    }
    for (const profile of [1, 2, 3]) {
      this.registerCapabilityListener(`brink_profile_${profile}`, (value) =>
        this.setProfileFlow(profile, value));
    }
    this.registerCapabilityListener('brink_bypass_temperature', (value) =>
      this.setBypassTemperature(value));
    this.registerCapabilityListener('brink_bypass_hysteresis', (value) =>
      this.setBypassHysteresis(value));

    this.schedulePoll();
  }

  async migrateDisplayCapabilities() {
    const obsoleteCapabilities = ['brink_fan_mode_picker_v2'];
    for (const capability of obsoleteCapabilities) {
      if (this.hasCapability(capability)) await this.removeCapability(capability);
    }

    // Behoud bestaande sensoren en hun Insights-history; voeg alleen toe.
    for (const capability of DEVICE_CAPABILITIES) {
      if (!this.hasCapability(capability)) await this.addCapability(capability);
    }
  }

  onDeleted() {
    this.stopped = true;
    if (this.pollTimer) this.homey.clearTimeout(this.pollTimer);
    this.cancelFlowRefresh();
  }

  onUninit() {
    this.onDeleted();
  }

  async onSettings({ newSettings, changedKeys }) {
    if (changedKeys.includes('poll_interval_seconds')) this.schedulePoll(newSettings.poll_interval_seconds);
  }

  schedulePoll(interval) {
    if (this.stopped) return;
    if (this.pollTimer) this.homey.clearTimeout(this.pollTimer);
    const seconds = Number(interval || this.getSetting('poll_interval_seconds') || 15);
    this.pollTimer = this.homey.setTimeout(async () => {
      await this.poll().catch(this.error);
      this.schedulePoll(seconds);
    }, Math.max(10, seconds) * 1000);
  }

  async poll() {
    try {
      const status = await this.client.getStatus();
      this.validateSchema(status);
      await this.applyStatus(status);
      this.validateStatus(status);
      await this.setAvailable();
    } catch (error) {
      await this.setUnavailable(`Brink400 niet bereikbaar: ${error.message}`);
      throw error;
    }
  }

  validateStatus(status) {
    for (const key of ['fan_mode_age_ms', 'bypass_status_age_ms', 'outside_temperature_age_ms']) {
      if (!Number.isFinite(status[key]) || status[key] > FAST_MAX_AGE_MS) {
        throw new Error(`${key} is te oud`);
      }
    }
  }

  validateSchema(status) {
    if (!status || status.schema_version !== 1) throw new Error('onbekend statuscache-schema');
    if (status.target_slave && status.target_slave !== this.target.slave) {
      throw new Error(`verkeerd eBUS-doel ${status.target_slave}; verwacht ${this.target.slave}`);
    }
    if (status.target_family && status.target_family !== this.target.family) {
      throw new Error(`verkeerde toestelfamilie ${status.target_family}`);
    }
    if (status.device_model && !status.device_model.startsWith(this.target.family)) {
      throw new Error(`uitgelezen model ${status.device_model} past niet bij ${this.target.family}`);
    }
  }

  async setValue(capability, value) {
    if (value === null || value === undefined || !this.hasCapability(capability)) return;
    await this.setCapabilityValue(capability, value).catch(this.error);
  }

  async applyStatus(status) {
    const previousBypass = this.getCapabilityValue('brink_bypass_status');
    const previousMode = this.getCapabilityValue('brink_fan_mode');
    const previousOutside = this.getCapabilityValue('measure_temperature.outside');
    const bypass = String(status.bypass_status || '').toLowerCase();
    const mode = String(status.fan_mode || '').toLowerCase();
    const validBypass = BYPASS_STATES.has(bypass);
    const validMode = FAN_MODES.has(mode);

    await Promise.all([
      this.setValue('brink_fan_mode', validMode ? mode : null),
      this.setValue('brink_fan_mode_display', validMode ? mode : null),
      this.setValue('brink_bypass_status', validBypass ? bypass : null),
      this.setValue('brink_bypass_open', validBypass ? bypass === 'open' : null),
      this.setValue('measure_temperature.inside', status.inside_temperature_c),
      this.setValue('measure_temperature.outside', status.outside_temperature_c),
      this.setValue('brink_actual_inlet_flow', status.actual_inlet_flow_m3h),
      this.setValue('brink_actual_exhaust_flow', status.actual_exhaust_flow_m3h),
      this.setValue('alarm_filter', status.filter_dirty == null ? null : Boolean(status.filter_dirty)),
      this.setValue('brink_switch_position', status.switch_position),
      this.setValue('brink_device_model', status.device_model),
      this.setValue('brink_profile_0', status.airflow_mode_0_m3h),
      this.setValue('brink_profile_1', status.airflow_mode_1_m3h),
      this.setValue('brink_profile_2', status.airflow_mode_2_m3h),
      this.setValue('brink_profile_3', status.airflow_mode_3_m3h),
      this.setValue('brink_bypass_temperature', status.bypass_temperature_c),
      this.setValue('brink_bypass_hysteresis', status.bypass_hysteresis_c),
      this.setValue('brink_profile_1_display', status.airflow_mode_1_m3h),
      this.setValue('brink_profile_2_display', status.airflow_mode_2_m3h),
      this.setValue('brink_profile_3_display', status.airflow_mode_3_m3h),
      this.setValue('brink_bypass_temperature_display', status.bypass_temperature_c),
      this.setValue('brink_bypass_hysteresis_display', status.bypass_hysteresis_c),
    ]);

    if (validBypass && previousBypass !== null && previousBypass !== bypass) {
      await this.driver.bypassChangedTrigger.trigger(this, { status: bypass }, {});
    }
    if (validMode && previousMode !== null && previousMode !== mode) {
      await this.driver.fanModeChangedTrigger.trigger(this, { mode }, {});
      if (!this.writeInProgress) this.scheduleFlowRefresh();
    }
    if (previousOutside !== null && previousOutside !== status.outside_temperature_c) {
      await this.driver.outsideTemperatureChangedTrigger.trigger(
        this, { temperature: status.outside_temperature_c }, {});
    }
  }

  async runWrite(path, body, expectedStatus, confirmedValue) {
    if (this.writeInProgress) throw new Error('Er loopt al een Brink400-opdracht.');
    this.writeInProgress = true;
    try {
      await this.client.post(path, body); // exactly one POST attempt
      const deadline = Date.now() + COMMAND_TIMEOUT_MS;
      while (Date.now() < deadline) {
        await sleep(250);
        const command = await this.client.getCommand();
        if (command && command.state === 'complete') {
          if (confirmedValue) {
            await this.setValue(confirmedValue.capability, confirmedValue.value);
          }
          await this.refreshAfterWrite(expectedStatus);
          return command;
        }
        if (command && ['bus-request-failed', 'send-rejected', 'send-failed', 'timed-out'].includes(command.state)) {
          throw new Error(`Brink400-opdracht eindigde als ${command.state}`);
        }
      }
      throw new Error('Geen definitief Brink400-opdrachtresultaat binnen 5 seconden.');
    } finally {
      this.writeInProgress = false;
    }
  }

  async refreshAfterWrite(expectedStatus) {
    // Firmware schedules one targeted eBUS readback after a completed write.
    // Wait for that cache update and only poll HTTP; never repeat the write.
    await sleep(2000);
    const deadline = Date.now() + WRITE_REFRESH_TIMEOUT_MS;
    do {
      try {
        const status = await this.client.getStatus();
        this.validateSchema(status);
        await this.applyStatus(status);
        if (!expectedStatus || expectedStatus(status)) {
          this.validateStatus(status);
          await this.setAvailable();
          return;
        }
      } catch (error) {
        this.error(`Directe Brink400-readback mislukt: ${error.message}`);
      }
      await sleep(750);
    } while (Date.now() < deadline);
    this.log('Brink400-write is voltooid; gerichte readback volgt via de normale poller.');
  }

  setFanMode(mode) {
    if (!FAN_MODES.has(mode)) throw new Error('Ongeldige ventilatiestand.');
    if (this.writeInProgress) throw new Error('Er loopt al een Brink400-opdracht.');
    if (this.getCapabilityValue('brink_fan_mode') === mode) return Promise.resolve();
    return this.runWrite('/api/v1/brink/mode', { mode },
      (status) => String(status.fan_mode || '').toLowerCase() === mode,
      { capability: 'brink_fan_mode', value: mode })
      .then((result) => { this.scheduleFlowRefresh(); return result; });
  }

  cancelFlowRefresh() {
    this.flowRefreshGeneration = (this.flowRefreshGeneration || 0) + 1;
    if (this.flowRefreshTimer) this.homey.clearTimeout(this.flowRefreshTimer);
    this.flowRefreshTimer = null;
  }

  scheduleFlowRefresh() {
    if (this.stopped) return;
    this.cancelFlowRefresh();
    const generation = this.flowRefreshGeneration;
    let remaining = 12;
    const sample = async () => {
      if (generation !== this.flowRefreshGeneration) return;
      this.flowRefreshTimer = null;
      try {
        if (!this.writeInProgress) {
          // Alleen HTTP-cache; firmware verzorgt de gerichte eBUS-metingen.
          await this.poll();
        }
      } catch (error) {
        this.log(`Extra debietmeting overgeslagen: ${error.message}`);
      }
      remaining -= 1;
      if (remaining > 0 && generation === this.flowRefreshGeneration) {
        this.flowRefreshTimer = this.homey.setTimeout(sample, 3000);
      }
    };
    this.flowRefreshTimer = this.homey.setTimeout(sample, 3000);
  }

  setProfileFlow(profile, flow) {
    const numericProfile = Number(profile);
    const numericFlow = Number(flow);
    return this.runWrite('/api/v1/brink/profile',
      { profile: numericProfile, flow_m3h: numericFlow },
      (status) => Number(status[`airflow_mode_${numericProfile}_m3h`]) === numericFlow,
      { capability: `brink_profile_${numericProfile}`, value: numericFlow })
      .then((result) => { this.scheduleFlowRefresh(); return result; });
  }

  setBypassMode(mode) {
    const expected = mode === 'open'
      ? (status) => ['opening', 'open'].includes(String(status.bypass_status || '').toLowerCase())
      : mode === 'closed'
        ? (status) => ['closing', 'closed'].includes(String(status.bypass_status || '').toLowerCase())
        : null;
    return this.runWrite('/api/v1/brink/bypass', { mode }, expected);
  }

  setBypassTemperature(temperature) {
    const numericTemperature = Number(temperature);
    return this.runWrite('/api/v1/brink/bypass/temperature',
      { temperature_c: numericTemperature },
      (status) => Number(status.bypass_temperature_c) === numericTemperature,
      { capability: 'brink_bypass_temperature', value: numericTemperature });
  }

  setBypassHysteresis(hysteresis) {
    const numericHysteresis = Number(hysteresis);
    return this.runWrite('/api/v1/brink/bypass/hysteresis',
      { hysteresis_c: numericHysteresis },
      (status) => Number(status.bypass_hysteresis_c) === numericHysteresis,
      { capability: 'brink_bypass_hysteresis', value: numericHysteresis });
  }

  isBypassOpen() {
    return this.getCapabilityValue('brink_bypass_status') === 'open';
  }

  isOutsideAbove(value) {
    return Number(this.getCapabilityValue('measure_temperature.outside')) > Number(value);
  }

  isInsideAbove(value) {
    return Number(this.getCapabilityValue('measure_temperature.inside')) > Number(value);
  }

  isOutsideCoolerThanInside(difference) {
    const inside = Number(this.getCapabilityValue('measure_temperature.inside'));
    const outside = Number(this.getCapabilityValue('measure_temperature.outside'));
    return Number.isFinite(inside) && Number.isFinite(outside) && inside - outside >= Number(difference);
  }
};
