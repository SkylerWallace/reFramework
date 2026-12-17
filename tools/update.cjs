// Release maintainer tool. Only the public coordinates enter the build.
'use strict';
const crypto = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const [action, key, version, output] = process.argv.slice(2);
const write = (file, data) => fs.writeFileSync(file, data, {flag:'wx', mode:0o600});

if (action === 'key') {
    const pair = crypto.generateKeyPairSync('ec', {namedCurve:'prime256v1'});
    write(key, pair.privateKey.export({type:'pkcs8',format:'pem'}));
    write(key + '.pub', pair.publicKey.export({type:'spki',format:'pem'}));
    process.exit(0);
}

if (!/^(0|[1-9]\d{0,4})(\.(0|[1-9]\d{0,4})){2}$/.test(version)) throw Error('Expected stable x.y.z');
const pub = crypto.createPublicKey(fs.readFileSync(key)).export({format:'jwk'});
if (pub.crv !== 'P-256') throw Error('Use a P-256 release key');
const hex = [pub.x,pub.y].map(v=>Buffer.from(v,'base64url').toString('hex')).join('');

if (action === 'config' || action === 'lab') {
    const lab = action === 'lab' ? '#define RF_TEST_FEED 1\n' : '';
    write(output, lab + '#define RF_UPDATE_VERSION "' + version + '"\n#define RF_UPDATE_KEY "' + hex + '"\n');
} else if (action === 'extension') {
    fs.mkdirSync(output);
    for (const file of ['info.json','index.js'])
        fs.copyFileSync(path.join(__dirname,'vortex',file),path.join(output,file));
    write(path.join(output,'public.pem'),crypto.createPublicKey(fs.readFileSync(key)).export({type:'spki',format:'pem'}));
} else if (action === 'sign') {
    // Stable standalone ZIPs use stored entries. Sign exact byte ranges to
    // keep the Windows companion free of general-purpose archive extraction.
    const zip = fs.readFileSync(path.join(output,'reFramework.zip'));
    if (zip.length > 64*1024*1024) throw Error('Package exceeds updater limit');
    const hash = data=>crypto.createHash('sha256').update(data).digest('hex');
    let text = 'rfw1\n' + version + '\n' + hash(zip) + '\n';
    let pos = 0;
    const bin = 'End/Binaries/Win64/';
    const folders = ['End/', 'End/Binaries/', bin];
    const files = ['D3DCompiler_43.dll','reFrameworkHost.exe','ThirdPartyNotices.txt'];
    for (const file of [...folders, ...files.map(name=>bin+name)]) {
        if (zip.readUInt32LE(pos)!==0x04034b50 || zip.readUInt16LE(pos+6) || zip.readUInt16LE(pos+8))
            throw Error('Expected stored release ZIP');
        const size = zip.readUInt32LE(pos+18);
        const end = pos+30+zip.readUInt16LE(pos+26);
        if (zip.toString('utf8',pos+30,end)!==file) throw Error('Unexpected release layout');
        const start = end + zip.readUInt16LE(pos+28);
        pos = start + size;
        if (file.endsWith('/')) {
            if (size) throw Error('Expected empty folder');
            continue;
        }
        if (!size || pos>zip.length) throw Error('Invalid size');
        text += hash(zip.subarray(start,pos))+' '+start+' '+size+'\n';
    }
    if (zip.readUInt32LE(pos)!==0x02014b50 || zip.readUInt32LE(zip.length-22)!==0x06054b50 ||
        zip.readUInt16LE(zip.length-12)!==folders.length+files.length) throw Error('Unexpected central directory');
    const sig = crypto.sign('sha256',Buffer.from(text),{key:fs.readFileSync(key), dsaEncoding:'ieee-p1363'});
    write(path.join(output,'reFramework.update'),text+sig.toString('hex')+'\n');
} else throw Error('Use key, config, lab, extension, or sign');
