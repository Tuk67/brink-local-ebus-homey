'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
function fixture({disconnected=false,supported=true,wrong=false,lostReply=false,noChange=false}={}) {
  const calls=[];
  const context={module:{exports:{}}, require:name=>name==='homey'?{Device:class{}}:require(path.resolve(__dirname,'../drivers/brink400',name)),Set,Date,Promise,setTimeout};
  vm.runInNewContext(fs.readFileSync(path.join(__dirname,'../drivers/brink400/device.js'),'utf8'),context);
  const d=new context.module.exports();
  d.homey={__:key=>key}; d.getStoreValue=key=>({adapterMac:'02:11:22:33:44:55'})[key];
  d.target={family:'Excellent400'};
  d.client={
    getAdapterStatus:async()=>({WIFI:{MAC_Address:wrong?'02:11:22:33:44:66':'02:11:22:33:44:55'}}),
    getCapabilities:async()=>({schema_version:1,target_family:'Excellent400',target_slave:'7c'}),
    getAuthStatus:async()=>({paired:!disconnected,disconnected,reconnect_supported:supported}),
    post:async route=>{calls.push(route);if(!noChange)disconnected=route.endsWith('/disconnect');if(lostReply)throw Error('lost response');},
    getStatus:async()=>({}),
  };
  d.validateSchema=()=>{};d.validateStatus=()=>{};d.applyStatus=async()=>{};
  d.cancelFlowRefresh=()=>{};d.setAvailable=async()=>{d.available=true;};d.setUnavailable=async()=>{d.available=false;};
  return {d,calls};
}
test('disconnect and reconnect retain state externally and block controls',async()=>{
 const {d,calls}=fixture();
 await d.setConnectionEnabled(false);assert.equal(d.available,false);assert.equal(d.connectionDisconnected,true);
 assert.throws(()=>d.setFanMode('normal'),/disconnected/);
 await d.setConnectionEnabled(true);assert.equal(d.available,true);assert.equal(d.connectionDisconnected,false);
 assert.deepEqual(calls,['/api/v1/brink/disconnect','/api/v1/brink/reconnect']);
});
test('lost mutation response is resolved by reading, without another POST',async()=>{
 for(const disconnected of [false,true]){
  const {d,calls}=fixture({disconnected,lostReply:true});await d.setConnectionEnabled(disconnected);
  assert.equal(calls.length,1);assert.equal(d.connectionDisconnected,!disconnected);
 }
 const {d,calls}=fixture({lostReply:true,noChange:true});await assert.rejects(d.setConnectionEnabled(false),/lost response/);assert.equal(calls.length,1);
});
test('wrong adapter, unsupported firmware and concurrent work prevent mutation',async()=>{
 for(const config of [{wrong:true},{supported:false}]){
  const {d,calls}=fixture(config);await assert.rejects(d.setConnectionEnabled(false));assert.equal(calls.length,0);
 }
 for(const flag of ['writeInProgress','pollInProgress','repairInProgress']){
  const {d,calls}=fixture();d[flag]=true;await assert.rejects(d.setConnectionEnabled(false),/busy/);assert.equal(calls.length,0);
 }
});
test('already requested state is a no-op; restart can read disconnected state',async()=>{
 const {d,calls}=fixture({disconnected:true});await d.getConnectionState();assert.equal(d.connectionDisconnected,true);
 await d.setConnectionEnabled(false);assert.equal(calls.length,0);
});
test('malformed state cannot be reported as a successful reconnection',async()=>{
 const {d,calls}=fixture({disconnected:true});let reads=0;
 d.client.getAuthStatus=async()=>++reads===1?{paired:false,disconnected:true,reconnect_supported:true}:{};
 await assert.rejects(d.setConnectionEnabled(true),/connection_uncertain/);assert.equal(calls.length,1);
 assert.equal(d.repairInProgress,false);
});

test('confirmed reconnect succeeds even while measurements are warming up',async()=>{
 const {d,calls}=fixture({disconnected:true});d.validateStatus=()=>{throw Error('waiting');};
 const result=await d.setConnectionEnabled(true);assert.equal(result.disconnected,false);
 assert.equal(d.available,false);assert.equal(calls.length,1);
});
