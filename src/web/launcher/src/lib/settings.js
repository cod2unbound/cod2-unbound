/* What the launcher keeps in this browser: the launch settings (name, display, graphics, game version), the queued
 * config import and the page's own settings. Moved from the hand-written home.js and settings.js with the same
 * storage record, so a player's saved choices carry over. */
import {pageEnv} from './env.js';

export const downloadLimits = [512, 1024, 2048, 4096, 8192, 16384];
export const validLimit = value => downloadLimits.includes(value) ? value : 0;
export const limitName = value => value < 1024 ? value + ' MB' : value / 1024 + ' GB';

export class LauncherSettings {
  constructor(env = pageEnv) {
    this.env = env;
    this.key = env.GameLaunch.scope + 'preferences';
    this.listeners = new Set();
    this.problem = '';
    this.preferences = env.GameLaunch.settings();
    this.page = this.pageSettings();
    try {
      const record = JSON.parse(env.localStorage.getItem(this.key) || '{}');
      this.preferences = env.GameLaunch.settings(record);
      this.page = this.pageSettings(record.page);
    } catch { this.problem = 'Saved settings are unavailable. Using your game profile.'; }
  }

  subscribe(listener) {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }
  emit() { for (const listener of this.listeners) listener(); }

  /* Page settings never reach the game. Unknown values fall back to the defaults. */
  pageSettings(page) {
    return {
      appearance: ['light', 'dark'].includes(page?.appearance) ? page.appearance : 'system',
      autoRefresh: page?.autoRefresh === true,
      newerNotice: page?.newerNotice !== false,
      // The file name of the config loaded last, shown on Home. The download limit stays out of memory on
      // purpose: it is read from storage each time, so a stale tab can never set it back.
      configName: typeof page?.configName === 'string' ? page.configName.slice(0, 255) : '',
    };
  }

  storedLimit() {
    try { return validLimit(JSON.parse(this.env.localStorage.getItem(this.key))?.page?.downloadLimit); }
    catch { return 0; }
  }

  pending() { return this.env.GameConfig.pending(this.env.GameLaunch.scope); }

  cancelImport() {
    const current = JSON.parse(this.env.localStorage.getItem(this.key) || '{}');
    if (!current.pending) return;
    this.save(current, null, {...this.pageSettings(current.page), configName: current.previousConfigName || ''});
  }

  /* Save launch settings, an import (undefined keeps the queued one, null clears it) and page settings together.
   * @param {object} options
   * @param {object|null} [config]
   * @param {Record<string, any>} [page] */
  save(options, config = this.pending(), page = this.page) {
    const next = this.env.GameLaunch.settings(options);
    // A version change or an old settings window must not re-enable cleanup.
    if (page.downloadLimit === undefined) page = {...page, downloadLimit: this.storedLimit()};
    // A replacement is only queued. Remember the last applied name across
    // further file choices and page reloads until the game consumes the queue.
    let previousConfigName;
    if (config?.script) {
      const current = JSON.parse(this.env.localStorage.getItem(this.key) || '{}');
      previousConfigName = current.pending ? current.previousConfigName : this.pageSettings(current.page).configName;
    }
    this.env.localStorage.setItem(this.key, JSON.stringify({...next, page, pending: config?.script, previousConfigName}));
    this.preferences = next;
    this.page = this.pageSettings(page);
    this.emit();
  }

  /* The theme the page shows for a choice: the system's, or the one picked. */
  theme(choice = this.page.appearance, prefersLight = this.env.matchMedia?.('(prefers-color-scheme: light)').matches) {
    return choice === 'system' ? (prefersLight ? 'light' : 'dark') : choice;
  }
}
