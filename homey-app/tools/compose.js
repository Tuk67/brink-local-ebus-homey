'use strict';

const path = require('node:path');
const HomeyApp = require('homey/lib/App');
const HomeyCompose = require('homey/lib/HomeyCompose');

HomeyCompose.buildIfUsed(HomeyApp, path.resolve(__dirname, '..'))
  .catch((error) => {
    console.error(error);
    process.exitCode = 1;
  });
