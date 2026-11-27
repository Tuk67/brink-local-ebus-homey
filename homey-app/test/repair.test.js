'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const {adapterIdentity, checkRepair, prepareDevice, storedTarget} = require('../lib/pairing');
const mac = '02:11:22:33:44:55';
const caps = {schema_version:1, target_family:'Excellent400', target_slave:'7c'};
const status = {schema_version:1, target_family:'Excellent400', target_slave:'7c',
 outside_temperature_c:10, fan_mode_age_ms:1, bypass_status_age_ms:1, outside_temperature_age_ms:1};
function fixture({otherMac=mac, paired=true, stale=false, saveFails=false, applyFails=false}={}) {
 const calls=[];
 class Client {
  constructor(options) {this.host=options.host;this.token=options.token;calls.push(['client',options]);}
  async getAdapterStatus() {calls.push(['identity']);return {WIFI:{MAC_Address:otherMac}};}
  async getCapabilities() {return caps;}
  async getAuthStatus() {return {paired};}
  async getStatus() {return {...status, fan_mode_age_ms:stale?999999:1};}
  async post() {calls.push(['POST']);throw Error('unexpected POST');}
 }
 const context={module:{exports:{}},require:name=>{
  if(name==='homey')return {Device:class {}};
  if(name.endsWith('/BrinkClient'))return {BrinkClient:Client};
  return require(path.resolve(__dirname,'../drivers/brink400',name));
 },Set,Date,Promise,setTimeout};
 vm.runInNewContext(fs.readFileSync(path.join(__dirname,'../drivers/brink400/device.js'),'utf8'),context);
 const device=new context.module.exports();
 const store={host:'192.168.10.40',adapterMac:mac,token:'private-test-key',targetFamily:'Excellent400',targetSlave:'7c',pairingVersion:1};
 device.log=()=>{};device.homey={__:key=>key};device.getStoreValue=key=>store[key];device.getData=()=>({id:'old-ip-based-id'});
 device.setStoreValue=async(key,value)=>{calls.push(['store',key,value]);if(saveFails)throw Error('storage unavailable');store[key]=value;};
 device.client=new Client({host:store.host,token:store.token});
 device.target={family:'Excellent400',slave:'7c',host:store.host,id:'old-ip-based-id'};
 device.applyStatus=async()=>{if(applyFails)throw Error('capability unavailable');};
 device.setAvailable=async()=>{};
 return {device,store,calls,Client};
}
test('adapter identity is normalized and malformed/multicast identities rejected',()=>{
 assert.equal(adapterIdentity({WIFI:{MAC_Address:'02:AA:BB:CC:DD:EE'}}),'02:aa:bb:cc:dd:ee');
 for(const value of [undefined,'','00:00:00:00:00:00','ff:ff:ff:ff:ff:ff','01:11:22:33:44:55','x'])
  assert.throws(()=>adapterIdentity({WIFI:{MAC_Address:value}}),/invalid_adapter/);
});
test('new device identity is independent of its IP address',async()=>{
 const make=host=>prepareDevice({host,family:'Excellent400',devices:[],createClient:()=>({
  getAuthStatus:async()=>({paired:false,initial_pairing_available:true}),getCapabilities:async()=>caps,
  getAdapterStatus:async()=>({WIFI:{MAC_Address:mac}}),
 })});
 assert.equal((await make('192.168.10.40')).data.id,(await make('192.168.10.41')).data.id);
});
test('repair changes only host, retains token/device identity and makes no POST',async()=>{
 const {device,store,calls}=fixture();const before={...store};
 await device.repairAddress('192.168.10.41');
 assert.deepEqual(store,{...before,host:'192.168.10.41'});
 assert.equal(storedTarget(device).id,'old-ip-based-id');
 assert.equal(calls.filter(c=>c[0]==='POST').length,0);
 const clients=calls.filter(c=>c[0]==='client');
 assert.equal(clients[1][1].token,undefined); // all identity checks are anonymous
 assert.equal(device.client.host,'192.168.10.41');
});
test('wrong adapter cannot receive saved token or change address',async()=>{
 const {device,store,calls}=fixture({otherMac:'02:11:22:33:44:66'});
 await assert.rejects(device.repairAddress('192.168.10.41'),/identity_mismatch/);
 assert.equal(store.host,'192.168.10.40');assert.equal(device.client.host,store.host);
 assert.equal(calls.filter(c=>c[0]==='client').slice(1).every(c=>c[1].token===undefined),true);
 assert.equal(calls.some(c=>c[0]==='store'),false);
});
test('unpaired adapter and stale readings cannot replace the stored address',async()=>{
 for(const config of [{paired:false},{stale:true}]){
  const {device,store}=fixture(config);await assert.rejects(device.repairAddress('192.168.10.41'));
  assert.equal(store.host,'192.168.10.40');assert.equal(device.repairInProgress,false);
 }
});
test('storage failure retains old client; UI failure rolls back saved address',async()=>{
 for(const config of [{saveFails:true},{applyFails:true}]){
  const {device,store}=fixture(config);const old=device.client;
  await assert.rejects(device.repairAddress('192.168.10.41'));
  assert.equal(store.host,'192.168.10.40');assert.equal(device.client,old);
  assert.equal(device.target.host,'192.168.10.40');assert.equal(device.repairInProgress,false);
 }
});
test('busy write or poll rejects repair, and busy repair rejects actuator commands',async()=>{
 for(const flag of ['writeInProgress','pollInProgress','repairInProgress']){
  const {device,store,calls}=fixture();device[flag]=true;
  await assert.rejects(device.repairAddress('192.168.10.41'),/busy/);
  assert.equal(store.host,'192.168.10.40');assert.equal(calls.length,1);
 }
 const {device}=fixture();device.repairInProgress=true;
 await assert.rejects(device.runWrite('/api/v1/brink/mode',{mode:'normal'}),/busy/);
});
test('missing saved identity is not learned from a replacement address',async()=>{
 const {device,store,calls}=fixture();delete store.adapterMac;
 await assert.rejects(device.repairAddress('192.168.10.41'),/identity_missing/);
 assert.equal(calls.length,1);assert.equal(store.host,'192.168.10.40');
});

test('existing paired device initialization learns identity without pairing or changing capabilities',async()=>{
 const {device,store,calls}=fixture();delete store.adapterMac;
 store.needsPairing=false;
 device.error=()=>{};device.migrateDisplayCapabilities=async()=>{};
 device.poll=async()=>{};device.registerCapabilityListener=()=>{};device.schedulePoll=()=>{};
 await device.onInit();
 assert.equal(store.adapterMac,mac);assert.equal(store.token,'private-test-key');
 assert.equal(device.target.id,'old-ip-based-id');
 assert.equal(calls.some(c=>c[0]==='POST'),false);
 assert.deepEqual(calls.filter(c=>c[0]==='store').map(c=>c[1]),['adapterMac']);
});
test('an identity mismatch blocks an actuator POST',async()=>{
 const {device,calls}=fixture({otherMac:'02:11:22:33:44:66'});
 await assert.rejects(device.runWrite('/api/v1/brink/mode',{mode:'normal'}),/identity/);
 assert.equal(calls.some(c=>c[0]==='POST'),false);
 assert.equal(device.writeInProgress,false);
});

test('earliest 400 store without model fields migrates from immutable data identity',async()=>{
 const {device,store,calls}=fixture();
 delete store.adapterMac;delete store.targetFamily;delete store.targetSlave;delete store.pairingVersion;
 device.getData=()=>({id:'brink-excellent400-021122334455'});
 device.error=()=>{};device.log=()=>{};device.migrateDisplayCapabilities=async()=>{};
 device.poll=async()=>{};device.registerCapabilityListener=()=>{};device.schedulePoll=()=>{};
 await device.onInit();
 assert.equal(device.target.family,'Excellent400');assert.equal(device.target.slave,'7c');
 assert.equal(store.adapterMac,mac);assert.equal(device.target.id,'brink-excellent400-021122334455');
 assert.equal(calls.some(c=>c[0]==='POST'),false);
});
test('earliest-store identity cannot be rebound to another physical adapter',async()=>{
 const {device,store}=fixture({otherMac:'02:11:22:33:44:66'});
 delete store.adapterMac;delete store.targetFamily;delete store.targetSlave;delete store.pairingVersion;
 device.getData=()=>({id:'brink-excellent400-021122334455'});
 device.target=storedTarget(device);
 await assert.rejects(device.ensureAdapterIdentity(),/identity/);
 assert.equal(store.adapterMac,undefined);
});
