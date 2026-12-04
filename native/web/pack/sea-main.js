// The game's program (a Node single executable): the Premium Web Runtime next to it (runtime/) runs the game next to it (game/).
const path = require('path'), Module = require('module');
const dir = path.dirname(process.execPath);
process.env.PW_GAME = process.env.PW_GAME || path.join(dir, 'game');
Module.createRequire(path.join(dir, 'runtime', 'boot.js'))('./boot.js');
