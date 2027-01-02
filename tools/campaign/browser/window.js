'use strict';
// A fresh frame per stage gives the VM, engine globals, SDL and worker pool
// the same lifetime as a native process. The parent owns only files and saves.
const archives = document.querySelector('#archives');
const catalogue = document.querySelector('#catalogue');
const launch = document.querySelector('#launch');
const statusLine = document.querySelector('#status');

function pickedFiles() {
  const names = new Set();
  const files = [];
  for (const file of archives.files) {
    const name = file.name.toLowerCase();
    if (!/^(?:iw_\d\d|localized_[a-z]+_iw\d\d)\.iwd$/.test(name)) continue;
    if (names.has(name)) throw Error('Choose each game archive once.');
    names.add(name);
    files.push({path:'main/' + name, file});
  }
  if (!names.has('iw_00.iwd')) throw Error('Choose the game archives in main.');
  if (!catalogue.files.length) throw Error('Choose a campaign catalogue.');
  files.push({path:'catalogue', file:catalogue.files[0]});
  return files;
}

function openProfile(name = 'campaign-window') {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open(name, 1);
    request.onblocked = () => reject(Error('Close other campaign tabs first.'));
    request.onupgradeneeded = () => request.result.createObjectStore('checkpoints');
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
}

// Match play.py's window record. Only import known numeric options from
// storage. An invalid record must not prevent Continue or change the save.
function windowOptions(record) {
  if (typeof record !== 'string' || record.length > 512 || /[^\t\n\r -~]/.test(record)) return null;
  const fields = record.trim().split(/\s+/);
  const [version, sensitivity, pitch, volume, subtitles] = fields;
  const reduced = fields[25];
  if (version !== '2' || fields.length !== 26 || !/^[01]$/.test(reduced) ||
      !/^[01]$/.test(subtitles) ||
      !fields.slice(1, 4).every(n => /^-?\d+(?:\.\d+)?$/.test(n)) ||
      sensitivity < 0.01 || sensitivity > 100 || pitch < -1 || pitch > 1 ||
      volume < 0 || volume > 1) return null;
  const codes = fields.slice(5, 25);
  if (!codes.every(n => /^-?\d{1,3}$/.test(n))) return null;
  const keys = codes.map(Number);
  if (new Set(keys).size !== keys.length ||
      !keys.every(k => (k >= -5 && k <= -1) || (k >= 4 && k < 512 && k !== 41))) return null;
  return {
    COD2_CAMPAIGN_SENSITIVITY:sensitivity, COD2_CAMPAIGN_M_PITCH:pitch,
    COD2_CAMPAIGN_SND_VOLUME:volume, COD2_CAMPAIGN_CG_SUBTITLES:subtitles,
    COD2_CAMPAIGN_KEYS:keys.join(' '), COD2_CAMPAIGN_REDUCED:reduced
  };
}

function readProfile(db, key = 'current') {
  return new Promise((resolve, reject) => {
    const request = db.transaction('checkpoints').objectStore('checkpoints').get(key);
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
}

function publish(db, bytes, rotate, key = 'current') {
  return new Promise((resolve, reject) => {
    const transaction = db.transaction('checkpoints', 'readwrite');
    const store = transaction.objectStore('checkpoints');
    transaction.oncomplete = () => resolve();
    transaction.onabort = () => reject(transaction.error);
    if (rotate) {
      const prior = store.get('current');
      prior.onsuccess = () => {
        if (prior.result) store.put(prior.result, 'previous');
      };
    }
    store.put(bytes, key);
  });
}

async function runStage(db, files, request, check) {
  const current = await readProfile(db);
  const options = windowOptions(await readProfile(db, 'options'));
  const frame = document.createElement('iframe');
  frame.title = 'Campaign';
  frame.src = 'client.html';
  try {
    return await new Promise((resolve, reject) => {
      frame.onerror = () => reject(Error('Could not load the campaign.'));
      frame.onload = () => {
        const host = frame.contentWindow;
        if (!host?.startCampaign) {
          reject(Error('Could not load the campaign client.'));
          return;
        }
        host.focus();
        host.startCampaign({files, current, options, request, check,
          publish: (bytes, rotate) => publish(db, bytes, rotate),
          finished(code, next, record) {
            if (record == null) return resolve({code, next});
            if (!windowOptions(record)) return reject(Error('Could not save campaign options.'));
            publish(db, record, false, 'options').then(() => resolve({code, next}), reject);
          },
          failed: text => reject(Error(text))}).catch(reject);
      };
      document.body.append(frame);
    });
  } finally {
    frame.remove();
  }
}

async function play() {
  const files = pickedFiles();
  const db = await openProfile();
  try {
    let request = 'menu';
    while (request !== 'done') {
      const {next} = await runStage(db, files, request);
      if (!next) throw Error('The campaign stopped. Check your game files and saved version.');
      request = next;
    }
  } finally {
    db.close();
  }
}

function ready() {
  launch.disabled = !(archives.files.length && catalogue.files.length);
}
archives.onchange = catalogue.onchange = ready;
launch.onclick = async () => {
  launch.disabled = true;
  try {
    if (!crossOriginIsolated) throw Error('Open this page with the local campaign server.');
    await navigator.locks.request('campaign-window', {ifAvailable:true}, async lock => {
      if (!lock) throw Error('Close the campaign in the other tab first.');
      await play();
      statusLine.textContent = 'Campaign closed.';
    });
  } catch (error) {
    statusLine.textContent = error.message;
  } finally {
    ready();
  }
};
