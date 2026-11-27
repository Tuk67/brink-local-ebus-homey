'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const http = require('node:http');
const crypto = require('node:crypto');
const {LegacyFirmwareClient} = require('../lib/LegacyFirmwareClient');

const status = 'version: v7.1.1\r\nadapter_hw_version: 7.0\r\npwm_value: 130\r\n';
const form = "<form enctype='multipart/form-data'><input type='file' name='update'></form>";
const expected = {version:'v7.1.1', hardware:'7.0', pwm:130};
const image = Buffer.alloc(256, 0); image[0] = 0xe9; image.writeUInt16LE(5,12);
const release = {family:'Excellent400', sha256:crypto.createHash('sha256').update(image).digest('hex')};

async function server(t, handler) {
  const s = http.createServer(handler);
  await new Promise(resolve => s.listen(0,'127.0.0.1',resolve));
  t.after(() => new Promise(resolve => {s.closeAllConnections();s.close(resolve);}));
  return new LegacyFirmwareClient({host:'127.0.0.1',port:s.address().port});
}

test('legacy upload sends exact binary once with Basic auth and reports only acceptance', async t => {
  let posts = 0;
  const c = await server(t,(req,res) => {
    if(req.url==='/status') return res.end(status);
    assert.equal(req.headers.authorization,`Basic ${Buffer.from('admin:test-password').toString('base64')}`);
    if(req.method==='GET') return res.end(form);
    posts++;
    const chunks=[];
    req.on('data', b=>chunks.push(b));req.on('end',()=>{
      const body=Buffer.concat(chunks);assert.equal(body.length,Number(req.headers['content-length']));
      const offset=body.indexOf(Buffer.from('\r\n\r\n'))+4;
      assert.deepEqual(body.subarray(offset,offset+image.length),image);
      res.end('Update Success! Rebooting...');
    });
  });
  assert.deepEqual(await c.upload({image,release,password:'test-password',expected}),{accepted:true,installedVerified:false});
  assert.equal(posts,1);
});

test('wrong password and unknown firmware never POST', async t => {
  let posts=0;
  const c=await server(t,(req,res)=>{if(req.method==='POST')posts++;if(req.url==='/status')return res.end(status);res.writeHead(401);res.end();});
  await assert.rejects(c.upload({image,release,password:'bad',expected}),/adapter_password_invalid/);
  const unknown=await server(t,(req,res)=>{if(req.method==='POST')posts++;res.end(status.replace('v7.1.1','v99'));});
  await assert.rejects(unknown.upload({image,release,password:'x',expected}),/unsupported_firmware/);
  assert.equal(posts,0);
});

test('bad digest, wrong chip and oversized image fail before network access', async () => {
  const c=new LegacyFirmwareClient({host:'invalid'});
  for(const bad of [Buffer.alloc(0),Buffer.alloc(0x140001),Buffer.from(image)]) {
    if(bad.length===image.length)bad[12]=0;
    await assert.rejects(c.upload({image:bad,release,password:'x',expected}),/firmware_integrity_failed/);
  }
  await assert.rejects(c.upload({image,release:{...release,sha256:'0'.repeat(64)},password:'x',expected}),/firmware_integrity_failed/);
});

test('HTTP 200 with updater error is not success and never retried', async t => {
  let posts=0;
  const c=await server(t,(req,res)=>{
    if(req.url==='/status')return res.end(status);
    if(req.method==='GET')return res.end(form);
    posts++;req.resume();res.end('Update error: Not enough space');
  });
  await assert.rejects(c.upload({image,release,password:'x',expected}),/firmware_upload_unconfirmed/);
  assert.equal(posts,1);
});

test('connection lost during upload remains uncertain without retry', async t => {
  let posts=0;
  const c=await server(t,(req,res)=>{
    if(req.url==='/status')return res.end(status);
    if(req.method==='GET')return res.end(form);
    posts++;req.socket.destroy();
  });
  await assert.rejects(c.upload({image,release,password:'x',expected}));
  assert.equal(posts,1);
});
