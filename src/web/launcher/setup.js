/* First run and Settings > Game Setup. The engine is loaded only on Launch or Join. */
function launcherSetup({paired, preferences, saveSettings}) {
  const el = id => document.getElementById(id);
  const put = (id, value) => { el(id).textContent = value; };
  const dialog = el('setup');
  const complete = GameLaunch.scope + 'setup';
  const direct = document.body.dataset.storage === 'direct';
  const steps = [
    ['welcome','Reporting for duty','Welcome to CoD2 Unbound','Get Started','Skip Setup'],
    ['dataStep','Game files','Add your game files','Continue','Choose at Launch'],
    ['keyStep','Multiplayer','Your CD key','Continue',''],
    ['playerStep','Make it yours','Make it yours','Continue','Skip for Now'],
    ['readyStep','Ready','Setup complete','Open CoD2 Unbound','Find a Server'],
  ];
  let step, busy, ready, inspected, config, changed, check;
  const bytes = size => size >= 1e9 ? (size/1e9).toFixed(2)+' GB' : Math.ceil(size/1e6)+' MB';

  function controls(working) {
    busy = working;
    for (const id of ['previous','later','next','pickInstall','ownConfig','keepConfig'])
      el(id).disabled = working;
    el('next').disabled = working || (step === 1 && !ready);
    if (step === 1) el('later').hidden = !!ready;
  }

  function show(index) {
    step = index;
    const [page,stamp,title,next,later] = steps[index];
    for (const [id] of steps) el(id).hidden = id !== page;
    el('welcomeMark').hidden = index !== 0;
    el('steps').value = index + 1;
    put('stepCount','Step '+(index+1)+' of '+steps.length);
    put('stepLabel',stamp);
    put('setupHeading',title);
    put('next',next);
    put('later',later);
    el('later').hidden = !later;
    el('previous').hidden = index === 0;
    put('setupProblem','');
    controls(false);
    el('setupContent').scrollTop = 0;
    el('setupHeading').focus({preventScroll:true});
  }

  function describe(files) {
    const total = files.reduce((sum,file) => sum + file.size, 0);
    return files.length+' files · '+bytes(total);
  }

  function dataReady(message, hosted = false) {
    ready = message;
    el('folderGuide').hidden = true;
    put('fileStatus',message);
    put('dataPrompt',hosted ? 'Multiplayer archives available' : 'Game folder selected');
    el('pickInstall').hidden = hosted;
    if (hosted) put('fileHelp','The game checks and loads these files when it starts.');
  }

  async function filesStep() {
    show(1);
    if (inspected) return;
    controls(true);
    const current = check = {};
    put('fileStatus','Checking game files…');
    try {
      const folders = paired ? ['stock/', 'cod2x/'] : [''];
      const available = [];
      for (const path of folders) {
        const manifest = await HostedAssets.manifest(new URL(path+'game-data/',document.baseURI));
        if (check !== current) return;
        if (manifest) available.push(path);
      }
      if (available.length === folders.length) {
        dataReady(paired ? 'File lists found for both editions.' : 'Multiplayer file list found.', true);
        return;
      }
      if (available.length) put('setupProblem','Only one edition has a file list. Choose a folder for the other edition.');
      put('fileStatus','');
      if (direct) {
        const handle = await Cod2Fs.getSavedHandle();
        if (current === check && handle) dataReady('Folder remembered. You may need to allow access at launch.');
      } else if (Cod2Fs.hasOpfs()) {
        const meta = await Cod2Fs.getCacheMeta();
        if (current === check && meta?.files.length) dataReady(describe(meta.files)+' in browser storage.');
      }
    } catch (error) {
      if (check !== current) return;
      put('fileStatus','');
      put('setupProblem','Could not check saved files. You can try again when you launch.');
    } finally {
      if (check === current) {
        check = null;
        inspected = true;
        controls(false);
      }
    }
  }

  function progress(info) {
    if (info.phase === 'scan') put('fileStatus','Checking the selected folder…');
    if (!info.bytesTotal) return;
    const bar = el('copyProgress');
    bar.max = info.bytesTotal;
    bar.value = info.bytesDone;
    bar.hidden = false;
    put('fileStatus','File '+info.fileIndex+' of '+info.fileCount+' · '+bytes(info.bytesDone)+' of '+bytes(info.bytesTotal));
  }

  async function selectFolder(getSelection) {
    if (busy || step !== 1 || el('pickInstall').hidden) return;
    controls(true);
    put('setupProblem','');
    try {
      const {handle, files} = await getSelection();
      if (handle && handle.kind !== 'directory') throw Error('Choose a folder containing the game.');
      if (direct) {
        if (!handle) throw Error('Choose your folder when the game starts on this browser.');
        const install = await Cod2Fs.enumerateInstall(handle);
        dataReady(describe(install.files)+' in the selected folder.');
      } else {
        if (!Cod2Fs.hasOpfs()) throw Error('Browser storage is unavailable. Choose the folder at launch.');
        let meta;
        if (handle) meta = await Cod2Fs.ingestHandle(handle, progress);
        else {
          const wanted = Cod2Fs.folderFiles(files);
          if (!wanted.length) throw Error('No game archives found. Choose the folder containing main.');
          meta = await Cod2Fs.cacheFolderFiles(wanted, progress);
        }
        dataReady(describe(meta.files)+' in browser storage.');
      }
    } catch (error) {
      put('fileStatus',ready || '');
      if (error.name !== 'AbortError') put('setupProblem',error.name === 'QuotaExceededError' ?
        'There is not enough browser storage. Free some space and try again.' : error.message);
    } finally {
      el('copyProgress').hidden = true;
      el('folderInput').value = '';
      controls(false);
    }
  }

  el('pickInstall').onclick = () => Cod2Fs.hasFsAccess() ?
    selectFolder(async () => ({handle:await Cod2Fs.pickDirectory()})) : el('folderInput').click();
  el('folderInput').onchange = event => {
    const files = event.target.files;
    if (files.length) return selectFolder(() => ({files}));
  };
  el('dropZone').ondragover = event => event.preventDefault();
  el('dropZone').ondrop = event => {
    event.preventDefault();
    const item = event.dataTransfer.items[0];
    if (!item?.getAsFileSystemHandle) return put('setupProblem','Use Choose Folder to add your files.');
    return selectFolder(async () => ({handle:await item.getAsFileSystemHandle()}));
  };

  function showConfig(value) {
    config = value;
    el('ownConfig').setAttribute('aria-pressed',String(!!value));
    el('keepConfig').setAttribute('aria-pressed',String(!value));
    put('setupReview',value ? GameConfig.summary(value) : '');
    put('setupProblem','');
  }
  el('keepConfig').onclick = () => { changed = true; showConfig(null); };
  el('ownConfig').onclick = () => el('setupFile').click();
  el('setupFile').onchange = async event => {
    const file = event.target.files[0];
    if (!file || busy) return;
    controls(true);
    try {
      showConfig(await GameConfig.read(file));
      changed = true;
    } catch (error) { put('setupProblem',error.message); }
    finally { event.target.value = ''; controls(false); }
  };

  function summary() {
    show(4);
    put('dataSummary',ready || 'Choose a game folder when you launch.');
    put('nameSummary',preferences().name || 'Game profile');
    put('profileSummary',config ? 'Config queued for your next launch.' : 'Using the game profile’s settings.');
  }

  function rememberDismissal() {
    try { localStorage.setItem(complete,'1'); } catch { /* Continue without a saved preference. */ }
  }

  function finish(servers) {
    rememberDismissal();
    dialog.close('finish');
    if (servers) location.hash = 'servers';
  }

  el('walkthrough').onsubmit = event => {
    event.preventDefault();
    if (busy || el('next').disabled) return;
    if (step === 0) return filesStep();
    if (step === 4) return finish(false);
    if (step === 3) {
      try {
        saveSettings({...preferences(),name:el('setupName').value.trim()}, changed ? config : undefined);
        changed = false;
        config = GameConfig.pending(GameLaunch.scope);
        summary();
      } catch (error) { put('setupProblem',error.message); }
      return;
    }
    show(step+1);
  };
  el('previous').onclick = () => show(step-1);
  el('later').onclick = () => {
    if (step === 0 || step === 4) return finish(step === 4);
    if (step === 1) return show(2);
    if (step === 3) {
      resetPlayer();
      summary();
    }
  };
  function resetPlayer() {
    changed = false;
    el('setupName').value = preferences().name;
    try { showConfig(GameConfig.pending(GameLaunch.scope)); }
    catch { showConfig(null); changed = true; }
  }
  function open() {
    ready = '';
    inspected = false;
    el('pickInstall').hidden = false;
    el('folderGuide').hidden = false;
    put('dataPrompt',Cod2Fs.hasFsAccess() ? 'Drag your Call of Duty 2 folder here' : 'Select your game folder');
    put('fileHelp',direct ? 'The game reads the folder directly. Keep it available while you play.' :
      'The browser keeps a local copy. Your original folder stays unchanged. Player profiles are skipped.');
    resetPlayer();
    dialog.returnValue = '';
    dialog.showModal();
    show(0);
  }
  dialog.oncancel = event => {
    if (check) check = null;
    else if (busy) return event.preventDefault();
    rememberDismissal();
  };
  el('reopenSetup').onclick = () => { el('settings').close(); open(); };
  // The desktop shortcut opens #home. Only deep links bypass the walkthrough.
  let first = !location.hash || location.hash === '#home';
  try {
    first = first && !localStorage.getItem(complete) && !localStorage.getItem(GameLaunch.scope+'preferences');
  } catch { /* Allow setup even without persistent storage. */ }
  try { first = first && !sessionStorage.getItem(GameLaunch.scope+'launched'); }
  catch { /* Tab storage can also be unavailable. */ }
  if (first) open();
}
