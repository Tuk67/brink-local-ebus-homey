'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');

const ROOT = path.resolve(__dirname, '..');
const read = (relative) => fs.readFileSync(path.join(ROOT, relative), 'utf8');

test('pairing uses explicit configurable adapter/slave identities and only posts after Add Device', () => {
  const driver = read('drivers/brink400/driver.js');
  const device = read('drivers/brink400/device.js');
  const targets = read('drivers/brink400/targets.js');
  const pairSection = driver.split('async onPairListDevices()', 2)[1];
  assert.match(targets, /host: '192\.0\.2\.40'/);
  assert.match(targets, /slave: '7c'/);
  assert.match(targets, /id: 'brink-excellent400-example'/);
  assert.match(targets, /host: '192\.0\.2\.30'/);
  assert.match(targets, /slave: '3c'/);
  assert.match(targets, /id: 'brink-excellent300-example'/);
  assert.match(pairSection, /capabilities\.target_slave !== target\.slave/);
  assert.match(pairSection, /capabilities\.target_family !== target\.family/);
  assert.doesNotMatch(pairSection, /\.pair\(/);
  assert.match(device, /this\.client\.pair\(token\)/);
  assert.match(device, /this\.getData\(\)\.id !== this\.target\.id/);
  assert.match(device, /status\.target_slave !== this\.target\.slave/);
  assert.doesNotMatch(read('drivers/brink400/driver.settings.compose.json'), /"host"/);
});

test('write path has one POST and read-only result polling', () => {
  const device = read('drivers/brink400/device.js');
  const runWrite = device.split('async runWrite', 2)[1].split('setFanMode', 1)[0];
  assert.equal((runWrite.match(/client\.post\(/g) || []).length, 1);
  assert.match(runWrite, /client\.getCommand\(\)/);
  assert.match(runWrite, /bus-request-failed/);
  assert.doesNotMatch(runWrite, /retry/i);
});

test('completed writes refresh the cache without repeating the write', () => {
  const device = read('drivers/brink400/device.js');
  const refresh = device.split('async refreshAfterWrite', 2)[1].split('setFanMode', 1)[0];
  assert.match(device, /await this\.refreshAfterWrite\(expectedStatus\)/);
  assert.match(device, /setValue\(confirmedValue\.capability, confirmedValue\.value\)/);
  assert.match(refresh, /client\.getStatus\(\)/);
  assert.match(refresh, /applyStatus\(status\)/);
  assert.doesNotMatch(refresh, /client\.post\(/);
  assert.match(device, /validateSchema\(status\);\s*await this\.applyStatus\(status\);\s*this\.validateStatus\(status\)/);
});

test('availability tolerates one non-retried fast-poll miss', () => {
  const device = read('drivers/brink400/device.js');
  assert.match(device, /FAST_MAX_AGE_MS = 240000/);
  assert.match(device, /status\[key\] > FAST_MAX_AGE_MS/);
});

test('Homey presentation hides duplicates and supports inverted conditions', () => {
  const fanMode = JSON.parse(read('.homeycompose/capabilities/brink_fan_mode.json'));
  const fanModePicker = JSON.parse(read('.homeycompose/capabilities/brink_fan_mode_picker_v2.json'));
  assert.deepEqual(fanMode.values.map(({ id }) => id), ['holiday', 'reduced', 'normal', 'high']);
  assert.equal(fanMode.getable, true);
  assert.equal(fanMode.setable, false);
  assert.equal(fanMode.uiComponent, null);
  assert.deepEqual(fanModePicker.values.map(({ id }) => id), ['holiday', 'reduced', 'normal', 'high']);
  assert.equal(fanModePicker.getable, true);
  assert.equal(fanModePicker.setable, false);
  assert.equal(fanModePicker.uiComponent, null);
  assert.equal(JSON.parse(read('.homeycompose/capabilities/brink_bypass_open.json')).uiComponent, null);
  assert.equal(JSON.parse(read('.homeycompose/capabilities/brink_profile_0.json')).uiComponent, null);

  const flow = JSON.parse(read('drivers/brink400/driver.flow.compose.json'));
  for (const condition of flow.conditions) assert.match(condition.title.en, /^!\{\{/);
});

test('visible layer contains the selected readings, writes and flow cards', () => {
  const manifest = JSON.parse(read('drivers/brink400/driver.compose.json'));
  assert.deepEqual(manifest.capabilities, [
    'brink_fan_mode_display', 'brink_actual_inlet_flow',
    'measure_temperature.outside', 'measure_temperature.inside',
    'brink_bypass_status', 'brink_bypass_temperature_display',
    'brink_bypass_hysteresis_display', 'alarm_filter',
    'brink_profile_1_display', 'brink_profile_2_display', 'brink_profile_3_display',
    'brink_switch_position',
    'brink_fan_mode',
    'brink_set_mode_holiday', 'brink_set_mode_reduced',
    'brink_set_mode_normal', 'brink_set_mode_high',
    'brink_bypass_temperature', 'brink_bypass_hysteresis',
    'brink_profile_1', 'brink_profile_2', 'brink_profile_3',
  ]);
  for (const capability of [
    'brink_fan_mode', 'brink_bypass_status', 'measure_temperature.inside',
    'measure_temperature.outside', 'brink_actual_inlet_flow',
    'alarm_filter', 'brink_profile_1',
    'brink_profile_2', 'brink_profile_3', 'brink_bypass_temperature',
    'brink_bypass_hysteresis',
  ]) assert.ok(manifest.capabilities.includes(capability), capability);
  for (const removed of [
    'brink_actual_exhaust_flow', 'brink_bypass_open',
    'brink_device_model', 'brink_profile_0',
    'brink_fan_mode_picker_v2',
  ]) assert.ok(!manifest.capabilities.includes(removed), removed);
  for (const migrationOnly of [
    'brink_set_mode_holiday', 'brink_set_mode_reduced',
    'brink_set_mode_normal', 'brink_set_mode_high',
  ]) assert.doesNotThrow(() => JSON.parse(read(`.homeycompose/capabilities/${migrationOnly}.json`)));

  assert.equal(manifest.capabilitiesOptions['measure_temperature.outside'].title.en, 'Inlet temperature');
  assert.equal(manifest.capabilitiesOptions['measure_temperature.inside'].title.en, 'Outlet temperature');

  const mirroredSensors = [
    'brink_fan_mode_display', 'brink_bypass_temperature_display',
    'brink_bypass_hysteresis_display', 'brink_profile_1_display',
    'brink_profile_2_display', 'brink_profile_3_display',
  ];
  for (const capability of mirroredSensors) {
    const definition = JSON.parse(read(`.homeycompose/capabilities/${capability}.json`));
    assert.equal(definition.getable, true, capability);
    assert.equal(definition.setable, false, capability);
    assert.equal(definition.uiComponent, 'sensor', capability);
  }

  const device = read('drivers/brink400/device.js');
  assert.doesNotMatch(device, /registerCapabilityListener\('brink_fan_mode'/);
  assert.doesNotMatch(device, /registerCapabilityListener\('brink_fan_mode_picker_v2'/);
  assert.doesNotMatch(device, /probeFanModePicker|fanModePickerV2Probe/);
  assert.match(device, /registerCapabilityListener\(`brink_set_mode_/);
  assert.match(device, /obsoleteCapabilities = \['brink_fan_mode_picker_v2'\]/);
  assert.match(device, /await this\.migrateDisplayCapabilities\(\)/);
  assert.match(device, /removeCapability\(capability\)/);
  assert.match(device, /addCapability\(capability\)/);
  for (const capability of mirroredSensors) {
    assert.match(device, new RegExp(`setValue\\('${capability}'`), capability);
  }

  const flow = JSON.parse(read('drivers/brink400/driver.flow.compose.json'));
  for (const id of ['bypass_changed', 'fan_mode_changed', 'outside_temperature_changed']) {
    assert.ok(flow.triggers.some((card) => card.id === id), id);
  }
  for (const id of ['bypass_is_open', 'inside_temperature_above', 'outside_temperature_above', 'outside_cooler_than_inside']) {
    assert.ok(flow.conditions.some((card) => card.id === id), id);
  }
  for (const id of ['set_fan_mode', 'set_profile_flow', 'set_bypass_mode']) {
    assert.ok(flow.actions.some((card) => card.id === id), id);
  }
});
