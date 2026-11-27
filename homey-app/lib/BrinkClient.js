'use strict';

const http = require('node:http');

class BrinkHttpError extends Error {
  constructor(statusCode, body) {
    super(`Brink adapter returned HTTP ${statusCode}`);
    this.name = 'BrinkHttpError';
    this.statusCode = statusCode;
    this.body = body;
  }
}

class BrinkClient {
  constructor({ host, token = '', timeoutMs = 4000, port = 80 }) {
    this.host = host;
    this.port = port;
    this.token = token;
    this.timeoutMs = timeoutMs;
  }

  setHost(host) {
    this.host = host;
  }

  setToken(token) {
    this.token = token;
  }

  async request(method, path, body, { authenticated = false } = {}) {
    const payload = body === undefined ? '' : JSON.stringify(body);
    const headers = { Accept: 'application/json' };
    if (payload) {
      headers['Content-Type'] = 'application/json';
      headers['Content-Length'] = Buffer.byteLength(payload);
    }
    if (authenticated) {
      if (!this.token) throw new Error('Brink bearer token is missing');
      headers.Authorization = `Bearer ${this.token}`;
    }

    return new Promise((resolve, reject) => {
      const req = http.request({
        host: this.host,
        port: this.port,
        method,
        path,
        headers,
      }, (res) => {
        const chunks = [];
        let length = 0;
        res.on('data', (chunk) => {
          length += chunk.length;
          if (length > 256 * 1024) {
            req.destroy(new Error('Brink response exceeds 256 KiB'));
            return;
          }
          chunks.push(chunk);
        });
        res.on('end', () => {
          const text = Buffer.concat(chunks).toString('utf8');
          let parsed = null;
          if (text) {
            try {
              parsed = JSON.parse(text);
            } catch (error) {
              reject(new Error(`Invalid JSON from Brink adapter: ${error.message}`));
              return;
            }
          }
          if ((res.statusCode || 500) < 200 || (res.statusCode || 500) >= 300) {
            reject(new BrinkHttpError(res.statusCode || 500, parsed));
            return;
          }
          resolve(parsed);
        });
      });
      req.setTimeout(this.timeoutMs, () => req.destroy(new Error('Brink request timed out')));
      req.on('error', reject);
      req.end(payload);
    });
  }

  getAdapterStatus() {
    return this.request('GET', '/api/v1/status');
  }

  getAuthStatus() {
    return this.request('GET', '/api/v1/brink/auth/status');
  }

  getCapabilities() {
    return this.request('GET', '/api/v1/brink/capabilities');
  }

  getStatus() {
    return this.request('GET', '/api/v1/brink/status');
  }

  pair(token) {
    this.setToken(token);
    return this.request('POST', '/api/v1/brink/pair', { token });
  }

  getCommand() {
    return this.request('GET', '/api/v1/brink/command');
  }

  post(path, body) {
    // Deliberately one HTTP attempt. Never add an automatic retry here.
    return this.request('POST', path, body, { authenticated: true });
  }
}

module.exports = { BrinkClient, BrinkHttpError };
