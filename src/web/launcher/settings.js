/* Launcher preferences stay out of the one-use game ticket. */
function launcherSettings(paired) {
  const el = id => document.getElementById(id);
  const put = (id, value) => { el(id).textContent = value; };
  const names = ['general','config','data','privacy','updates','about'];
  const system = matchMedia('(prefers-color-scheme: light)');
  let saved, checking, updating;

  function theme(value) {
    document.body.dataset.theme = value === 'system' ? (system.matches ? 'light' : 'dark') : value;
  }
  function apply(page) {
    saved = {
      appearance:['light','dark'].includes(page?.appearance) ? page.appearance : 'system',
      autoRefresh:page?.autoRefresh === true,
    };
    theme(saved.appearance);
  }
  system.addEventListener('change', () => theme(el('settings').open ? el('appearance').value : saved.appearance));
  el('appearance').onchange = () => theme(el('appearance').value);
  function refreshHint() {
    put('refreshHint', el('autoRefresh').checked ? 'Opening Servers contacts the relay and checks listed servers.' :
      'Off. Press Refresh to check listed servers.');
  }
  el('autoRefresh').onchange = refreshHint;

  // Match the launcher's ^digit colour runs. Team colours depend on the match.
  function preview() {
    const name = el('name').value.trim();
    const hint = el('nameHint');
    if (!name) {
      hint.textContent = 'Leave blank to use your game profile.';
      return;
    }
    hint.textContent = 'Shows as ';
    const parts = name.split(/\^(\d)/);
    for (let i=0; i<parts.length; i+=2) {
      if (!parts[i]) continue;
      const run = document.createElement('span');
      run.className = 'ink' + (parts[i-1] || '7');
      run.textContent = parts[i];
      hint.append(run);
    }
    hint.append(' · Use ^3 for gold and ^7 to reset.');
  }
  el('name').oninput = preview;

  async function storageStatus() {
    try {
      const kept = await navigator.storage.persisted();
      put('storageInfo',kept ? 'This site has persistent storage.' : 'The browser may clear site data when space runs low.');
    } catch { put('storageInfo','This browser does not report whether storage is persistent.'); }
  }

  // Setup caches the installation separately. Match its one- and two-level
  // game folders, including nested server mods such as mods/league.
  const list = el('downloadList');
  let review;
  function resetDownloads() {
    review = null;
    list.replaceChildren();
    el('downloadActions').hidden = true;
    el('reviewDownloads').disabled = false;
    put('downloadInfo','Review maps and mods saved by both editions.');
  }
  function downloadSize(bytes) {
    if (bytes < 1024) return bytes+' B';
    if (bytes < 1048576) return (bytes/1024).toFixed(1)+' KiB';
    return (bytes/1048576).toFixed(1)+' MiB';
  }
  async function reviewDownloads(remove) {
    const current = review = {};
    const button = el('reviewDownloads');
    button.disabled = true;
    el('downloadActions').hidden = true;
    list.replaceChildren();
    put('downloadInfo','Checking downloads…');
    try {
      if (!navigator.locks || !Cod2Fs.hasOpfs()) {
        put('downloadInfo','This browser cannot manage saved downloads.');
        return;
      }
      const result = await navigator.locks.request('cod2-player-home',{ifAvailable:true},async lock => {
        if (!lock || current !== review) return;
        let home;
        try { home = await Cod2Fs.opfsHomeDir(false); }
        catch (error) { if (error.name === 'NotFoundError') return []; throw error; }
        if (remove) {
          let dir = home;
          for (const name of remove.folders) dir = await dir.getDirectoryHandle(name);
          const handle = await dir.getFileHandle(remove.handle.name);
          const file = await handle.getFile();
          if (!await handle.isSameEntry(remove.handle) || file.size !== remove.bytes ||
              file.lastModified !== remove.time) return 'Downloads changed. Review the files again.';
          if (current !== review) return;
          await dir.removeEntry(handle.name);
        }
        const entries = [];
        async function collect(dir, folders) {
          for await (const handle of dir.values()) {
            if (current !== review) return;
            if (handle.kind === 'directory') {
              if (folders.length < 2 && !/^(players|profiles|save|saves|demos|screenshots)$/i.test(handle.name))
                await collect(handle, [...folders,handle.name]);
              continue;
            }
            if (!folders.length || handle.kind !== 'file' || !/\.iwd$/i.test(handle.name)) continue;
            const file = await handle.getFile();
            const path = [...folders,handle.name].join('/');
            entries.push({folders,handle,path,bytes:file.size,time:file.lastModified});
          }
        }
        await collect(home, []);
        return entries;
      });
      if (current !== review) return;
      if (!result) return put('downloadInfo','Close the game in the other tab and try again.');
      if (typeof result === 'string') return put('downloadInfo',result);
      if (!result.length) return put('downloadInfo','No downloaded maps or mods.');
      result.sort((a,b) => a.time-b.time || a.path.localeCompare(b.path));
      const total = result.reduce((sum,f) => sum+f.bytes,0);
      put('downloadInfo',result.length+(result.length === 1 ? ' file' : ' files')+' · '+downloadSize(total)+' · Oldest first');
      for (const entry of result) {
        const option = document.createElement('option');
        option.textContent = entry.path+' · '+downloadSize(entry.bytes);
        list.append(option);
      }
      current.entries = result;
      el('downloadActions').hidden = false;
    } catch {
      if (current === review) put('downloadInfo','Could not update downloads. Review the files again.');
    } finally {
      if (current === review) button.disabled = false;
    }
  }
  el('reviewDownloads').onclick = () => reviewDownloads();
  el('removeDownload').onclick = () => {
    const file = review?.entries?.[list.selectedIndex];
    if (file && confirm('Remove '+file.path+' ('+downloadSize(file.bytes)+') from both editions?\n\nYou will need to download it again to play. This takes effect immediately.'))
      return reviewDownloads(file);
  };

  async function files(verify) {
    const current = checking = {};
    const active = () => current === checking;
    const report = text => { if (active()) put('dataInfo',text); };
    const direct = document.body.dataset.storage === 'direct';
    el('checkFiles').disabled = true;
    report('Checking saved files…');
    try {
      if (direct) {
        const handle = await Cod2Fs.getSavedHandle();
        if (handle) {
          if (!verify) return report('A game folder is saved. The game reads it directly.');
          const permission = await Cod2Fs.queryHandlePermission(handle);
          if (permission !== 'granted') return report('Choose the folder again in Game Setup to allow access.');
          if (!active()) return;
          const install = await Cod2Fs.inspectInstall(handle);
          return report(install.files.length+' game files found in the selected folder.');
        }
      } else if (Cod2Fs.hasOpfs()) {
        const meta = await Cod2Fs.getCacheMeta();
        if (meta?.files.length) {
          let bytes = 0;
          for (const entry of meta.files) {
            if (!active()) return;
            bytes += entry.size;
            if (verify && (await Cod2Fs.readCached(entry)).size !== entry.size)
              return report('A saved file has changed size. Choose the folder again in Game Setup.');
          }
          const size = bytes >= 1e9 ? (bytes/1e9).toFixed(2)+' GB' : Math.ceil(bytes/1e6)+' MB';
          return report(meta.files.length+' files · '+size+' in browser storage.'+
            (verify ? ' All saved file sizes match.' : ''));
        }
      }
      if (!verify) return report('No local folder saved. Check Files to look for files on this site.');
      const paths = paired ? ['stock/', 'cod2x/'] : [''];
      let found = 0;
      for (const path of paths) {
        if (!active()) return;
        if (await HostedAssets.manifest(new URL(path+'game-data/',document.baseURI))) ++found;
      }
      report(found ? (found === paths.length ? 'This site provides the game file list. The game verifies files at launch.' :
        'This site provides files for only one edition. Choose a folder for the other.') : 'Choose a folder in Game Setup.');
    } catch {
      report('Could not verify the files. Check your installation in Game Setup.');
    } finally {
      if (active()) el('checkFiles').disabled = false;
    }
  }
  el('checkFiles').onclick = () => files(true);
  el('checkUpdate').onclick = async () => {
    const current = updating = new AbortController();
    const timer = setTimeout(() => current.abort(), 8000);
    el('checkUpdate').disabled = true;
    put('updateInfo','Checking this site…');
    try {
      const response = await fetch('launcher-revision.txt',{
        cache:'no-store',credentials:'omit',redirect:'error',signal:current.signal,
      });
      if (!response.ok) throw Error();
      const revision = (await response.text()).trim();
      if (!/^[a-f0-9]{64}$/.test(revision)) throw Error();
      if (updating === current) put('updateInfo',revision === document.body.dataset.revision ?
        'You have the current launcher for this site.' : 'This site has a different launcher. Save your settings and reload the page.');
    } catch {
      if (updating === current) put('updateInfo','Could not check the launcher. Try again later.');
    } finally {
      clearTimeout(timer);
      if (updating === current) {
        updating = null;
        el('checkUpdate').disabled = false;
      }
    }
  };
  put('aboutVersions', paired ? 'CoD2x 1.4.6.8 and Original 1.3' : el('edition').textContent);

  function select(name, focus = false) {
    checking = null;
    resetDownloads();
    for (const id of names) {
      const tab = el(id+'Tab');
      tab.setAttribute('aria-selected',String(name === id));
      tab.tabIndex = name === id ? 0 : -1;
      el(id+'Pane').hidden = name !== id;
    }
    const selected = el(name+'Tab');
    put('paneTitle',selected.textContent);
    el('settingsBody').scrollTop = 0;
    if (focus) selected.focus();
    if (name === 'data') {
      storageStatus();
      files(false);
    }
  }
  for (const [index,name] of names.entries()) {
    const tab = el(name+'Tab');
    tab.onclick = () => select(name);
    tab.onkeydown = event => {
      const next = {ArrowLeft:index-1, ArrowRight:index+1, Home:0, End:names.length-1}[event.key];
      if (!Number.isInteger(next)) return;
      event.preventDefault();
      select(names[(next+names.length)%names.length],true);
    };
  }
  return {
    apply,
    get saved() { return saved; },
    choices:() => ({appearance:el('appearance').value, autoRefresh:el('autoRefresh').checked}),
    open(pane) {
      el('appearance').value = saved.appearance;
      el('autoRefresh').checked = saved.autoRefresh;
      refreshHint();
      preview();
      select(pane);
      el('settings').showModal();
      el(pane+'Tab').focus();
    },
    close() {
      resetDownloads();
      checking = null;
      updating?.abort();
      updating = null;
      el('checkUpdate').disabled = false;
      put('updateInfo','Compare this launcher with the version on this site.');
      theme(saved.appearance);
    },
  };
}
