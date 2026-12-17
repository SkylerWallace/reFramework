// Drive the shipped bridge against real signed files and NTFS hardlinks.
// Only Vortex actions/events are simulated here.
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {monitor} = require('../tools/vortex/index.js');
const lab = path.resolve(process.argv[2]);
const key = fs.readFileSync(path.join(lab,'lab.pem.pub'));
const game = 'finalfantasy7rebirth';
const files = ['D3DCompiler_43.dll','reFrameworkHost.exe','ThirdPartyNotices.txt'];

async function run(mode) {
    const root = fs.mkdtempSync(path.join(lab,'bridge-'));
    const bin = path.join(root,'End','Binaries','Win64');
    const stage = path.join(root,'stage');
    fs.mkdirSync(bin,{recursive:true});
    const stagedBin=id=>path.join(stage,id,'End','Binaries','Win64');
    function unpack(version,id) {
        const dir = stagedBin(id);
        fs.mkdirSync(dir,{recursive:true});
        for (const file of files) {
            const src = file===files[2] ? path.join(__dirname,'..') : path.join(lab,version);
            fs.copyFileSync(path.join(src,file),path.join(dir,file));
        }
        if (mode==='extra' && id==='next') fs.writeFileSync(path.join(stage,id,'unexpected.txt'),'extra');
        return {id,installationPath:id,type:game+'-root'};
    }
    function deploy(id) {
        for (const file of files) {
            const dest = path.join(bin,file);
            if (fs.existsSync(dest)) fs.unlinkSync(dest);
            fs.linkSync(path.join(stagedBin(id),file),dest);
        }
    }
    const profile = {id:'p',gameId:game,modState:{old:{enabled:true}}};
    const state = {
        settings:{gameMode:{discovered:{[game]:{path:root}}}},
        persistent:{mods:{[game]:{old:unpack('1.0.0','old')}},deployment:{needToDeploy:{[game]:false}}}
    };
    deploy('old');
    let imports=0, deployments=0;
    const notifications=[];
    const noop = ()=>()=>{};
    const vortex = {
        selectors:{activeProfile:()=>profile,installPathForGame:()=>stage},
        actions:{
            setDownloadModInfo:noop,setModType:(g,id,type)=>()=>assert.equal(type,game+'-root'),setModAttributes:noop,setModAttribute:noop,
            setModEnabled:(p,id,enabled)=>()=>{assert.equal(p,profile.id);profile.modState[id]={enabled};}
        },
        util:{batchDispatch:(store,actions)=>actions.forEach(a=>store.dispatch(a))}
    };
    const api = {
        getState:()=>state, store:{dispatch:action=>action()},
        sendNotification:n=>notifications.push(n),
        events:{emit(event,...args) {
            const done=args.pop();
            if (event==='import-downloads') {
                imports++;
                done(['zip']);
            } else if (event==='start-install-download') {
                state.persistent.mods[game]={...state.persistent.mods[game],next:unpack('1.0.1','next')};
                if (mode==='concurrent') profile.modState.other={enabled:true};
                done(null,'next');
            } else {
                assert.equal(event,'deploy-mods');
                deploy(profile.modState.old.enabled?'old':'next');
                deployments++;
                done(mode==='rollback' && deployments===1 ? Error('deployment interrupted') : undefined);
            }
        }}
    };
    const tick=monitor(api,vortex,key);
    await tick();
    await tick();
    assert.equal(imports,0);
    const updates=path.join(bin,'reFramework','Updates');
    const token=fs.readFileSync(path.join(updates,'vortex.ready'),'utf8');
    const ref='9999999-1';
    const work=path.join(updates,ref);
    fs.cpSync(path.join(lab,'feed','v1.0.1'),work,{recursive:true});
    // Match the companion's version-specific staging name for Vortex imports.
    fs.renameSync(path.join(work,'reFramework.zip'),path.join(work,'reFramework-1.0.1-Standalone.zip'));
    fs.copyFileSync(path.join(lab,'feed','v1.0.0','reFramework.update'),path.join(work,'current.update'));
    if (mode==='tampered') fs.appendFileSync(path.join(work,'reFramework-1.0.1-Standalone.zip'),'bad');
    if (mode==='profile') profile.id='another';
    if (mode==='pending') state.persistent.deployment.needToDeploy[game]=true;
    fs.writeFileSync(path.join(updates,'vortex.pending'),token+'\n'+ref);
    await tick();
    await tick();
    const success=mode==='install';
    assert.equal(imports,success||mode==='rollback'||mode==='concurrent'||mode==='extra'?1:0);
    if (mode==='concurrent') assert.ok(profile.modState.other.enabled);
    assert.equal(deployments,success?1:mode==='rollback'?2:0);
    assert.equal(profile.modState.old.enabled,!success);
    if (mode!=='pending') assert.equal(notifications[0]?.type,success?'success':'error',JSON.stringify(notifications));
    for (const file of files) {
        const owner=path.join(stagedBin(success?'next':'old'),file);
        assert.equal(fs.statSync(path.join(bin,file),{bigint:true}).ino,fs.statSync(owner,{bigint:true}).ino);
    }
    console.log('Vortex '+mode+' passed');
}
(async()=>{
    for (const mode of ['install','rollback','tampered','profile','pending','concurrent','extra']) await run(mode);
})().catch(error=>{console.error(error);process.exitCode=1;});
