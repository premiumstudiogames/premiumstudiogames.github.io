// Marks the game's program as a Windows (GUI) program instead of a console one, so starting the game never opens a
// black console window with the engine's log in it. (The program is Node with the game inside; Node reopens its standard
// streams on NUL when there is no console, and the runtime writes its log to a file.)
// usage: node gui-subsystem.js "<game>.exe"
const fs = require('fs'); const f = process.argv[2]; const b = fs.readFileSync(f);
if (b.readUInt16LE(0) !== 0x5a4d) throw new Error('not an exe');
const pe = b.readUInt32LE(0x3c); if (b.readUInt32LE(pe) !== 0x4550) throw new Error('no PE header');
const opt = pe + 24, magic = b.readUInt16LE(opt); if (magic !== 0x20b && magic !== 0x10b) throw new Error('unknown optional header');
const at = opt + 68, was = b.readUInt16LE(at); if (was !== 3 && was !== 2) throw new Error('unexpected subsystem ' + was);
b.writeUInt16LE(2, at); fs.writeFileSync(f, b); console.log('subsystem', was, '-> 2 (windows gui)');
