'use strict';

const TARGETS = Object.freeze([
  Object.freeze({
    // RFC 5737 documentation address. Replace for a development install.
    host: '192.0.2.40',
    slave: '7c',
    family: 'Excellent400',
    id: 'brink-excellent400-example',
    name: 'Brink Excellent 400',
  }),
  Object.freeze({
    // RFC 5737 documentation address. Replace for a development install.
    host: '192.0.2.30',
    slave: '3c',
    family: 'Excellent300',
    id: 'brink-excellent300-example',
    name: 'Brink Excellent 300',
  }),
]);

const targetForHost = (host) => TARGETS.find((target) => target.host === host);

module.exports = { TARGETS, targetForHost };
