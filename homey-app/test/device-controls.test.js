'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const test = require('node:test');

function fixture() {
  const timers = new Map();
  let id = 0;
  const context = { module: { exports: {} }, require: (name) => {
    if (name === 'homey') return { Device: class {} };
    return require(path.resolve(__dirname, '../drivers/brink400', name));
  }, setTimeout: (cb) => { cb(); }, Promise, Set, Date };
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../drivers/brink400/device.js'), 'utf8'), context);
  const device = new context.module.exports();
  device.homey = {
    setTimeout: (cb, ms) => { timers.set(++id, { cb, ms }); return id; },
    clearTimeout: (key) => timers.delete(key),
  };
  device.log = () => {};
  device.getCapabilityValue = () => 'reduced';
  return { device, timers, next: async () => {
    const [key, value] = timers.entries().next().value;
    timers.delete(key);
    await value.cb();
  } };
}

test('migration removes only the picker and preserves sensor identities/history', async () => {
  const { device } = fixture();
  const caps = ['brink_fan_mode_display', 'brink_actual_inlet_flow', 'measure_temperature.outside', 'brink_fan_mode_picker_v2'];
  const removed = [];
  device.hasCapability = (c) => caps.includes(c);
  device.removeCapability = async (c) => { removed.push(c); caps.splice(caps.indexOf(c), 1); };
  device.addCapability = async (c) => caps.push(c);
  await device.migrateDisplayCapabilities();
  await device.migrateDisplayCapabilities();
  assert.deepEqual(removed, ['brink_fan_mode_picker_v2']);
  assert.equal(caps.filter(c => c.startsWith('brink_set_mode_')).length, 4);
});

test('same mode is a no-op; changed mode makes one write and starts measured refresh', async () => {
  const { device, timers } = fixture();
  const writes = [];
  device.runWrite = async (...args) => { writes.push(args); return 'complete'; };
  await device.setFanMode('reduced');
  assert.equal(writes.length, 0);
  assert.equal(await device.setFanMode('normal'), 'complete');
  assert.equal(writes.length, 1);
  assert.equal(writes[0][0], '/api/v1/brink/mode');
  assert.equal(writes[0][1].mode, 'normal');
  assert.equal(timers.size, 1);
  assert.throws(() => device.setFanMode('invalid'));
});

test('airflow follow-up is limited to twelve cache reads and stops on deletion', async () => {
  const { device, timers, next } = fixture();
  let polls = 0;
  device.client = {};
  device.poll = async () => { polls++; };
  device.scheduleFlowRefresh();
  for (let i = 0; i < 12; i++) await next();
  assert.equal(polls, 12); assert.equal(timers.size, 0);
  device.scheduleFlowRefresh(); device.scheduleFlowRefresh();
  assert.equal(timers.size, 1);
  device.onDeleted();
  assert.equal(timers.size, 0);
});

test('busy writes and failed extra reads do not trigger retries or further writes', async () => {
  const { device, timers, next } = fixture();
  let reads = 0;
  device.client = {};
  device.poll = async () => { reads++; throw new Error('offline'); };
  device.scheduleFlowRefresh();
  device.writeInProgress = true; await next();
  device.writeInProgress = false;
  for (let i = 0; i < 11; i++) await next();
  assert.equal(reads, 11); assert.equal(timers.size, 0);
});
