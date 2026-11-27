'use strict';
// Replaces the old placeholder generator; originals are never edited.
const { execFileSync } = require('node:child_process');
const path = require('node:path');
execFileSync(process.env.PYTHON || 'python', [path.join(__dirname, 'generate-assets.py')], { stdio: 'inherit' });
