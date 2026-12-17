'use strict';
// Vortex owns every deployment. The game can request a signed release
// for its current profile, never pick a destination, URL, or executable.
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const game = 'finalfantasy7rebirth';
const rootType = game + '-root';
const files = ['D3DCompiler_43.dll','reFrameworkHost.exe','ThirdPartyNotices.txt'];
function check(ok, message) { if (!ok) throw Error(message); }

function read(file, limit) {
    const stat = fs.lstatSync(file);
    check(stat.isFile() && stat.size <= limit, 'Unexpected update file');
    return fs.readFileSync(file);
}
function sha(bytes) { return crypto.createHash('sha256').update(bytes).digest('hex'); }

function release(file, key) {
    const raw = read(file,1024);
    const text = raw.subarray(0,-129);
    const signature = raw.subarray(-129,-1).toString('latin1');
    check(/^[0-9a-f]{128}$/.test(signature) && crypto.verify('sha256',text,
        {key,dsaEncoding:'ieee-p1363'},Buffer.from(signature,'hex')), 'Invalid update signature');
    const [magic,version,hash,...entries] = text.toString('utf8').trimEnd().split('\n');
    check(magic==='rfw1' && /^\d{1,5}\.\d{1,5}\.\d{1,5}$/.test(version) && entries.length===3,
        'Invalid release metadata');
    const order = version.split('.').reduce((acc,n)=>acc*100000+Number(n),0);
    return {version,order,hash, digests:entries.map(row=>row.split(' ')[0])};
}

function plain(folder) {
    check(fs.lstatSync(folder).isDirectory(),'Missing or linked directory');
    return folder;
}
function matches(dir, meta) {
    plain(dir);
    for (const [i,name] of files.entries())
        check(sha(read(path.join(dir,name),64*1024*1024))===meta.digests[i],'Package files changed');
}

function session(api,selectors) {
    const state=api.getState();
    const profile=selectors.activeProfile(state);
    if (profile?.gameId!==game) return;
    const root=state.settings.gameMode.discovered[game]?.path;
    if (!root) return;
    const bin=path.join(root,'End','Binaries','Win64');
    const stage=selectors.installPathForGame(state,game);
    const mods=state.persistent.mods[game] || {};
    const pending=state.persistent.deployment?.needToDeploy?.[game];
    return {bin,stage,profile,mods,pending};
}

function folder(session,mod) {
    const name=mod.installationPath;
    check(name && !/[\\/:]/.test(name) && name!=='.' && name!=='..','Unexpected package path');
    return path.join(session.stage,name);
}

// Only accept the signed three-file payload. Reject extra siblings and
// links at every level before enabling a package that deploys to game root.
function payload(session,mod) {
    let dir=plain(folder(session,mod));
    for (const child of ['End','Binaries','Win64']) {
        check(fs.readdirSync(dir).every(name=>name===child || name==='__folder_managed_by_vortex'),
            'Unexpected package directory');
        dir=plain(path.join(dir,child));
    }
    check(fs.readdirSync(dir).every(name=>files.includes(name)), 'Unexpected installed file');
    return dir;
}

function owns(session,mod) {
    if (!session.profile.modState[mod.id]?.enabled || mod.type!==rootType) return false;
    try {
        const source=payload(session,mod);
        return files.every(name=>{
            const a=fs.lstatSync(path.join(source,name),{bigint:true});
            const b=fs.lstatSync(path.join(session.bin,name),{bigint:true});
            return a.isFile() && b.isFile() && a.ino===b.ino && a.dev===b.dev && a.nlink===2n;
        });
    } catch { return false; }
}

function install(api,actions,archive) {
    return new Promise((resolve,reject)=>{
        api.events.emit('import-downloads',[archive],ids=>{
            if (!ids?.[0]) return reject(Error('Vortex import failed'));
            api.store.dispatch(actions.setDownloadModInfo(ids[0],'source','website'));
            api.events.emit('start-install-download',ids[0],true,(error,id)=>{
                if (error || !id) reject(error || Error('Vortex install failed'));
                else resolve(id);
            });
        });
    });
}
function deploy(api) {
    return new Promise((resolve,reject)=>api.events.emit('deploy-mods',err=>err ? reject(err) : resolve()));
}

async function apply(api,vortex,ctx,work,key) {
    const {actions,selectors,util}=vortex;
    const before=release(path.join(work,'current.update'),key);
    const next=release(path.join(work,'reFramework.update'),key);
    check(next.order>before.order,'Update must be newer');
    const archive=path.join(work,'reFramework-'+next.version+'-Standalone.zip');
    check(sha(read(archive,64*1024*1024))===next.hash,'Update download changed');
    function current() {
        const s=session(api,selectors);
        check(s && s.profile.id===ctx.profile && s.bin===ctx.bin && s.stage===ctx.stage,
            'Active Vortex profile changed');
        return s;
    }
    const initial=current();
    const old=initial.mods[ctx.old];
    check(!initial.pending && owns(initial,old),'Previous deployment changed');
    matches(initial.bin,before);
    // Import can yield to the player. Never use our deploy to apply other
    // mod changes or undo the player's decision to disable the old package.
    const enabledExceptUpdate = (s,except) => JSON.stringify(Object.keys(s.profile.modState)
        .filter(id=>id!==except && s.profile.modState[id]?.enabled).sort());
    const enabled=enabledExceptUpdate(initial);
    const id=await install(api,actions,archive);
    check(id!==old.id && !initial.mods[id],'Expected a new Vortex install');
    const toggle=(prior,newer)=>[
        actions.setModEnabled(ctx.profile,old.id,prior),
        actions.setModEnabled(ctx.profile,id,newer)
    ];
    const s=current();
    check(owns(s,old) && enabledExceptUpdate(s,id)===enabled,'Deployment changed during installation');
    matches(payload(s,s.mods[id]),next);
    try {
        util.batchDispatch(api.store,[
            actions.setModType(game,id,rootType),
            actions.setModAttributes(game,id,{customFileName:'reFramework '+next.version,version:next.version,source:'website'}),
            actions.setModAttribute(game,id,'modId',undefined),
            actions.setModAttribute(game,id,'fileId',undefined),
            ...toggle(false,true),
        ]);
        await deploy(api);
        const result=current();
        check(owns(result,result.mods[id]),'Updated files were not deployed');
        matches(result.bin,next);
    } catch (error) {
        current();
        util.batchDispatch(api.store,toggle(true,false));
        await deploy(api);
        matches(current().bin,before);
        throw error;
    }
}

function monitor(api,vortex,key) {
    let ctx, busy=false;
    return async function tick() {
        if (busy) return;
        busy=true;
        try {
            const s=session(api,vortex.selectors);
            if (!s || s.pending) {ctx=undefined;return;}
            const owners=Object.values(s.mods).filter(mod=>owns(s,mod));
            if (owners.length!==1) {ctx=undefined;return;}
            const old=owners[0].id;
            const base=path.join(s.bin,'reFramework');
            const root=path.join(base,'Updates');
            for (const dir of [base,root]) {
                if (!fs.existsSync(dir)) fs.mkdirSync(dir);
                plain(dir);
            }
            if (!ctx || ctx.profile!==s.profile.id || ctx.bin!==s.bin || ctx.old!==old || ctx.stage!==s.stage)
                ctx={profile:s.profile.id,bin:s.bin,stage:s.stage,old,token:crypto.randomBytes(16).toString('hex')};
            const ready=path.join(root,'vortex.ready');
            const pending=path.join(root,'vortex.pending');
            if (!fs.existsSync(pending)) {
                if (fs.existsSync(ready)) {
                    check(fs.lstatSync(ready).isFile() && fs.statSync(ready).nlink===1,'Unsafe marker');
                    if (read(ready,32).toString()===ctx.token) {
                        const now=new Date();
                        fs.utimesSync(ready,now,now);
                        return;
                    }
                    fs.unlinkSync(ready);
                }
                fs.writeFileSync(ready,ctx.token,{flag:'wx'});
                return;
            }
            const request=read(pending,128).toString();
            const [token,id]=request.split('\n');
            check(/^\d+-\d+$/.test(id),'Invalid update reference');
            if (token===ctx.token) {
                // Do not redeploy the running companion.
                try { process.kill(Number(id.split('-')[0]),0); return; }
                catch (error) { if (error.code!=='ESRCH') throw error; }
            }
            fs.renameSync(pending,path.join(root,crypto.randomBytes(12).toString('hex')+'.consumed'));
            check(token===ctx.token,'Update expired. Request it again inside Rebirth.');
            await apply(api,vortex,ctx,plain(path.join(root,id)),key);
            api.sendNotification({type:'success',message:'reFramework updated'});
            ctx=undefined;
        } catch (error) {
            api.sendNotification({id:'reframework-update-error',type:'error',message:String(error.message || error)});
        } finally {busy=false;}
    };
}

function main(context) {
    context.once(()=>{
        const tick=monitor(context.api,require('vortex-api'),fs.readFileSync(path.join(__dirname,'public.pem')));
        setInterval(tick,4000);
    });
    return true;
}
module.exports={default:main,monitor};
