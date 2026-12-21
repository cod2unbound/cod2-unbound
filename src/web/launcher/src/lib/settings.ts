/* What the launcher keeps in this browser: the launch settings (name, display, graphics, game version), the queued
 * config import and the page's own settings. Moved from the hand-written home.js and settings.js with the same
 * storage record, so a player's saved choices carry over. */
import {pageEnv} from './env.ts';
import type {LaunchPreferences} from './server-state.ts';
import type {PlayerConfig} from './profile-config.ts';

export type Appearance = 'light' | 'dark' | 'system';

interface PageSettings {
  appearance: Appearance;
  autoRefresh: boolean;
  newerNotice: boolean;
  configName: string;
}

interface SettingsEnvironment {
  GameLaunch: Pick<typeof GameLaunch, 'scope' | 'settings'>;
  GameConfig: Pick<typeof GameConfig, 'pending'>;
  localStorage: Pick<Storage, 'getItem' | 'setItem'>;
  matchMedia?: typeof matchMedia;
}

function fields(value: unknown): Record<string, unknown> {
  return value && typeof value === 'object' ? {...value} : {};
}

export const downloadLimits = [512, 1024, 2048, 4096, 8192, 16384];
export const validLimit = (value: unknown) => typeof value === 'number' && downloadLimits.includes(value) ? value : 0;
export const limitName = (value: number) => value < 1024 ? value + ' MB' : value / 1024 + ' GB';

export class LauncherSettings {
  readonly env;
  readonly key;
  readonly listeners = new Set<() => void>();
  problem = '';
  preferences: LaunchPreferences;
  page: PageSettings;

  constructor(env: SettingsEnvironment = pageEnv) {
    this.env = env;
    this.key = env.GameLaunch.scope + 'preferences';
    this.preferences = env.GameLaunch.settings();
    this.page = this.pageSettings();
    this.reload();
  }

  reload() {
    try {
      const record = this.read();
      this.preferences = this.env.GameLaunch.settings(record);
      this.page = this.pageSettings(record.page);
      this.problem = '';
    } catch {
      this.problem = 'Saved settings are unavailable. Using your game profile.';
      return;
    }
    this.emit();
  }

  private read() {
    const value: unknown = JSON.parse(this.env.localStorage.getItem(this.key) || '{}');
    if (!value || typeof value !== 'object') throw Error('Invalid saved settings.');
    return fields(value);
  }

  subscribe(listener: () => void) {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }
  emit() { for (const listener of this.listeners) listener(); }

  /* Page settings never reach the game. Unknown values fall back to the defaults. */
  pageSettings(input?: unknown): PageSettings {
    const page = fields(input);
    return {
      appearance: page.appearance === 'light' || page.appearance === 'dark' ? page.appearance : 'system',
      autoRefresh: page.autoRefresh === true,
      newerNotice: page.newerNotice !== false,
      // The file name of the config loaded last, shown on Home. The download limit stays out of memory on
      // purpose: it is read from storage each time, so a stale tab can never set it back.
      configName: typeof page.configName === 'string' ? page.configName.slice(0, 255) : '',
    };
  }

  storedLimit() {
    try { return validLimit(fields(this.read().page).downloadLimit); }
    catch { return 0; }
  }

  pending() { return this.env.GameConfig.pending(this.env.GameLaunch.scope); }

  recordProfileReset() {
    // Keep newer choices from another tab, including a replacement queued
    // while the browser was removing the file.
    const current = this.read();
    const page = fields(current.page);
    if (!current.pending) page.configName = '';
    this.env.localStorage.setItem(this.key, JSON.stringify({...current, page, previousConfigName: undefined}));
    this.page = this.pageSettings(page);
    this.preferences = this.env.GameLaunch.settings(current);
    this.emit();
  }

  cancelImport() {
    const current = this.read();
    if (!current.pending) return;
    const configName = typeof current.previousConfigName === 'string' ? current.previousConfigName : '';
    this.save(this.env.GameLaunch.settings(current), null, {...this.pageSettings(current.page), configName});
  }

  // Omit config to keep the queued import. Pass null to cancel it.
  save(options: LaunchPreferences, config?: PlayerConfig | null, page: PageSettings & {downloadLimit?: number} = this.page) {
    const next = this.env.GameLaunch.settings(options);
    // A reset or import in another tab can precede its storage event.
    // Keep the stored name with the queued file on unrelated edits.
    if (config === undefined) {
      config = this.pending();
      page = {...page, configName: this.pageSettings(this.read().page).configName};
    }
    // A version change or an old settings window must not re-enable cleanup.
    if (page.downloadLimit === undefined) page = {...page, downloadLimit: this.storedLimit()};
    // A replacement is only queued. Remember the last applied name across
    // further file choices and page reloads until the game consumes the queue.
    let previousConfigName;
    if (config?.script) {
      const current = this.read();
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
