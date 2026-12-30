const fs = require('fs');
const dir = process.argv[2];
const files = { 'content.txt': { size: fs.statSync(dir + '/content.txt').size, offset: '0' } };
const json = JSON.stringify({ files });
const headerSize = 8 + Buffer.byteLength(json);
// asar = [sizePickle: 04 | headerBufLen] + [headerPickle: payloadSize | jsonLen | json]
const headerPickle = Buffer.alloc(8 + Buffer.byteLength(json));
headerPickle.writeUInt32LE(4 + Buffer.byteLength(json), 0);
headerPickle.writeUInt32LE(Buffer.byteLength(json), 4);
Buffer.from(json).copy(headerPickle, 8);
const sizePickle = Buffer.alloc(8);
sizePickle.writeUInt32LE(4, 0);
sizePickle.writeUInt32LE(headerPickle.length, 4);
const content = fs.readFileSync(dir + '/content.txt');
const out = Buffer.concat([sizePickle, headerPickle, content]);
fs.writeFileSync(dir + '/test.asar', out);
console.log('asar written', out.length);
