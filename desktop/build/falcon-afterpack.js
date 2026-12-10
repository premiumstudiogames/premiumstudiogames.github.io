// Falcon 🦅 for the Premium Games app: Electron's fuses, flipped in the built program before the installer is made.
// It can't run as plain Node (ELECTRON_RUN_AS_NODE), ignores NODE_OPTIONS and --inspect, and loads its code only from
// its own app.asar (a folder put next to it is ignored).
const path = require('path');
const { flipFuses, FuseVersion, FuseV1Options } = require('@electron/fuses');
exports.default = async ctx => {
  if (ctx.electronPlatformName !== 'win32') return;
  const exe = path.join(ctx.appOutDir, ctx.packager.appInfo.productFilename + '.exe');
  await flipFuses(exe, { version: FuseVersion.V1, strictlyRequireAllFuses: false,
    [FuseV1Options.RunAsNode]: false, [FuseV1Options.EnableNodeOptionsEnvironmentVariable]: false,
    [FuseV1Options.EnableNodeCliInspectArguments]: false, [FuseV1Options.OnlyLoadAppFromAsar]: true });
  console.log('falcon: fuses set on ' + exe);
};
