'use strict';

const http = require('node:http');
const crypto = require('node:crypto');

// Transport for the explicitly supported upstream v7.1.1 IotWebConf updater.
// Caller must validate the local address and own the per-adapter operation lock.
// No retries, redirects, credentials in logs, or success based only on HTTP 200.
class LegacyFirmwareClient {
  constructor({host, port = 80, timeoutMs = 6000}) {
    this.host = host;
    this.port = port;
    this.timeoutMs = timeoutMs;
  }

  request(method, path, {body, password, timeoutMs = this.timeoutMs, contentType} = {}) {
    return new Promise((resolve, reject) => {
      const headers = {};
      if (password !== undefined) {
        if (typeof password !== 'string' || password.length > 128)
          return reject(new Error('adapter_password_invalid'));
        headers.Authorization = `Basic ${Buffer.from(`admin:${password}`, 'utf8').toString('base64')}`;
      }
      if (body) {
        headers['Content-Type'] = contentType;
        headers['Content-Length'] = body.length;
      }
      const req = http.request({host:this.host, port:this.port, method, path, headers}, res => {
        const chunks = [];
        let bytes = 0;
        res.on('data', chunk => {
          bytes += chunk.length;
          if (bytes > 64 * 1024) return req.destroy(new Error('adapter_response_too_large'));
          chunks.push(chunk);
        });
        res.on('error', reject);
        res.on('aborted', () => reject(new Error('adapter_response_interrupted')));
        res.on('end', () => resolve({status:res.statusCode, text:Buffer.concat(chunks).toString('utf8')}));
      });
      const timer = setTimeout(() => req.destroy(new Error('adapter_timeout')), timeoutMs);
      req.on('close', () => clearTimeout(timer));
      req.on('error', reject);
      req.end(body);
    });
  }

  async inspect() {
    const response = await this.request('GET', '/status');
    if (response.status !== 200) throw new Error('unsupported_firmware');
    const version = /^version:\s*([^\r\n]+)\s*$/m.exec(response.text)?.[1]?.trim();
    const hardware = /^adapter_hw_version:\s*([^\r\n]+)\s*$/m.exec(response.text)?.[1]?.trim();
    const pwm = Number(/^pwm_value:\s*(\d+)\s*$/m.exec(response.text)?.[1]);
    if (version !== 'v7.1.1' || hardware !== '7.0' || !Number.isInteger(pwm) || pwm < 1 || pwm > 255)
      throw new Error('unsupported_firmware');
    return {version, hardware, pwm, protocol:'iotwebconf-v711'};
  }

  async authenticate(password) {
    const response = await this.request('GET', '/firmware', {password});
    if (response.status === 401) throw new Error('adapter_password_invalid');
    if (response.status !== 200 || !/enctype=['"]multipart\/form-data['"]/i.test(response.text) ||
        !/name=['"]update['"]/i.test(response.text)) throw new Error('unsupported_updater');
  }

  static validateImage(image, release) {
    if (!Buffer.isBuffer(image) || image.length < 24 || image.length > 0x140000 ||
        image[0] !== 0xe9 || image.readUInt16LE(12) !== 5 ||
        !release || !['Excellent300', 'Excellent400'].includes(release.family) ||
        !/^[a-f0-9]{64}$/.test(release.sha256 || '') ||
        crypto.createHash('sha256').update(image).digest('hex') !== release.sha256)
      throw new Error('firmware_integrity_failed');
  }

  async upload({image, release, password, expected}) {
    LegacyFirmwareClient.validateImage(image, release);
    const actual = await this.inspect();
    if (!expected || actual.version !== expected.version || actual.hardware !== expected.hardware ||
        actual.pwm !== expected.pwm) throw new Error('adapter_changed');
    await this.authenticate(password);
    const boundary = `brink-${crypto.randomBytes(18).toString('hex')}`;
    const body = Buffer.concat([
      Buffer.from(`--${boundary}\r\nContent-Disposition: form-data; name="update"; filename="firmware.bin"\r\nContent-Type: application/octet-stream\r\n\r\n`),
      image, Buffer.from(`\r\n--${boundary}--\r\n`),
    ]);
    // Any interruption after this point has an uncertain outcome: reconcile by
    // reading the installed version. Never automatically call upload again.
    const response = await this.request('POST', '/firmware', {
      body, password, timeoutMs:60000, contentType:`multipart/form-data; boundary=${boundary}`,
    });
    if (response.status === 401) throw new Error('adapter_password_invalid');
    if (response.status !== 200 || !response.text.includes('Update Success! Rebooting...'))
      throw new Error('firmware_upload_unconfirmed');
    return {accepted:true, installedVerified:false};
  }
}

module.exports = {LegacyFirmwareClient};
