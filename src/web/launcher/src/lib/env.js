/* The page's globals as one object the controllers read from. The shared classic scripts (game_launch.js and the
 * others) declare their names with const or class at the top level, which makes them global bindings but not
 * properties of window, so they are named here. Tests pass their own object instead. */
/* global GameLaunch, GameConfig, HostedAssets, Cod2Fs, LauncherServers, CoD2GameTransport, PlayerKeyStore */
const shared = {
  GameLaunch: () => typeof GameLaunch === 'undefined' ? undefined : GameLaunch,
  GameConfig: () => typeof GameConfig === 'undefined' ? undefined : GameConfig,
  HostedAssets: () => typeof HostedAssets === 'undefined' ? undefined : HostedAssets,
  Cod2Fs: () => typeof Cod2Fs === 'undefined' ? undefined : Cod2Fs,
  LauncherServers: () => typeof LauncherServers === 'undefined' ? undefined : LauncherServers,
  CoD2GameTransport: () => typeof CoD2GameTransport === 'undefined' ? undefined : CoD2GameTransport,
  PlayerKeyStore: () => typeof PlayerKeyStore === 'undefined' ? undefined : PlayerKeyStore,
};

export const pageEnv = new Proxy(globalThis, {
  get(target, name) {
    if (Object.hasOwn(shared, name)) return shared[name]();
    const value = Reflect.get(target, name);
    return typeof value === 'function' && /^[a-z]/.test(String(name)) ? value.bind(target) : value;
  },
});
