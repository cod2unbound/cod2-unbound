(() => {
  'use strict';
  const byId = id => document.getElementById(id);
  const put = (id, value) => { byId(id).textContent = value; };
  const make = (tag, value = '') => {
    const node = document.createElement(tag);
    node.textContent = value;
    return node;
  };
  const configKey = GameLaunch.scope + 'preferences';
  const favorites = new Set(GameLaunch.readList('favorites'));
  const recent = GameLaunch.readList('recent');
  const modes = new Map([['tdm','Team Deathmatch'], ['sd','Search and Destroy'],
    ['hq','Headquarters'], ['ctf','Capture the Flag'], ['dm','Deathmatch']]);
  const requirements = server => [server.locked && 'Password', server.punkbuster && 'PunkBuster']
    .filter(Boolean).join(' + ');
  const editionName = extended => extended ? 'CoD2x' : 'Original 1.3';
  function version(server) {
    if (server.checkingEdition) return 'Checking version…';
    if (server.extended === null) return 'Unknown';
    return editionName(server.extended) + (server.lastKnownEdition ? ' (last confirmed)' : '');
  }
  const modeName = key => modes.get(key) || key || 'Unknown mode';
  // A missing public count can mean every slot is reserved. A preview
  // without a player count also cannot confirm a free slot.
  const hasRoom = ({players, capacity}) =>
    Number.isInteger(players) && Number.isInteger(capacity) && players < capacity;
  // The server sends an ID. Show the English titles from mp/CoD2maps.arena.
  const maps = new Map([
    ['mp_breakout', 'Villers-Bocage, France'],
    ['mp_brecourt', 'Brecourt, France'],
    ['mp_burgundy', 'Burgundy, France'],
    ['mp_carentan', 'Carentan, France'],
    ['mp_dawnville', 'St. Mere Eglise, France'],
    ['mp_decoy', 'El Alamein, Egypt'],
    ['mp_downtown', 'Moscow, Russia'],
    ['mp_farmhouse', 'Beltot, France'],
    ['mp_harbor', 'Rostov, Russia'],
    ['mp_leningrad', 'Leningrad, Russia'],
    ['mp_matmata', 'Matmata, Tunisia'],
    ['mp_railyard', 'Stalingrad, Russia'],
    ['mp_rhine', 'Wallendar, Germany'],
    ['mp_toujane', 'Toujane, Tunisia'],
    ['mp_trainstation', 'Caen, France']
  ]);
  const mapName = key => maps.get(key.toLowerCase())
    || key.replace(/^mp_/i, '').replaceAll('_',' ').replace(/\b\w/g, c => c.toUpperCase()) || 'Unknown map';
  const art = key => /toujane|matmata|decoy|elalamein|desert/.test(key) ? 'desert.svg'
    : /leningrad|stalingrad|moscow|railyard|harbor/.test(key) ? 'winter.svg' : 'village.svg';
  const paired = document.body.dataset.layout === 'paired';
  const extended = paired || byId('edition').textContent === 'CoD2x';
  const folder = useExtended => useExtended ? 'cod2x' : 'stock';
  byId('edition').hidden = paired;
  for (const id of ['version','versionRow','versionHelp','versionFilter']) byId(id).hidden = !paired;
  const settings = launcherSettings(paired, configKey);
  let preferences = GameLaunch.settings();
  settings.apply();
  try {
    const record = JSON.parse(localStorage.getItem(configKey) || '{}');
    preferences = GameLaunch.settings(record);
    settings.apply(record.page);
  } catch { put('notice', 'Saved settings are unavailable. Using your game profile.'); }

  // An unchanged dialog must not queue the same import again if another
  // tab has already applied it. Only a file selection or Clear changes it.
  let draft, reading, edited;
  function showImport(config) {
    draft = config;
    byId('discard').hidden = !draft;
    put('review',draft ? GameConfig.summary(draft) : 'No pending import.');
  }
  byId('config').onchange = async event => {
    const file = event.target.files[0];
    if (!file) return;
    reading = file;
    byId('save').disabled = true;
    put('problem','');
    try {
      const parsed = await GameConfig.read(file);
      if (file === reading) {
        showImport(parsed);
        edited = true;
      }
    } catch (error) {
      if (file === reading) {
        event.target.value = '';
        put('problem',error.message);
      }
    } finally {
      if (file === reading) {
        reading = null;
        byId('save').disabled = false;
      }
    }
  };
  byId('discard').onclick = () => {
    reading = null;
    byId('save').disabled = false;
    byId('config').value = '';
    edited = true;
    put('problem','');
    showImport(null);
  };
  byId('settings').onclose = () => {
    settings.close();
    reading = draft = null;
    byId('config').value = '';
  };
  function chips() {
    try { put('configChip', GameConfig.pending(GameLaunch.scope) ? 'Config ready' : 'Load Config'); }
    catch { put('configChip', 'Review Config'); }
    byId('version').value = folder(preferences.preferExtended);
    put('player', preferences.name || 'Game profile');
    put('display', {window:'This tab', fullscreen:'Full screen'}[preferences.display] || 'Game display');
  }
  function saveSettings(options, config = GameConfig.pending(GameLaunch.scope), page = settings.saved) {
    const next = GameLaunch.settings(options);
    // A version change or an old settings window must not re-enable cleanup.
    if (page.downloadLimit === undefined) page = {...page,downloadLimit:settings.storedLimit()};
    localStorage.setItem(configKey, JSON.stringify({...next, page, pending:config?.script}));
    preferences = next;
    settings.apply(page);
    chips();
    if (list.servers.get(selected)?.extended === null && !byId('join').disabled) showDetails();
  }
  chips();
  byId('version').onchange = () => {
    try {
      saveSettings({...preferences, preferExtended:byId('version').value === 'cod2x'});
      put('notice','');
    } catch {
      chips();
      put('notice','Could not save your game version.');
    }
  };
  document.querySelectorAll('[data-settings]').forEach(button => {
    button.onclick = () => {
      byId('name').value = preferences.name;
      byId('screen').value = preferences.display;
      byId('graphics').value = preferences.renderer;
      byId('preferred').value = folder(preferences.preferExtended);
      put('problem', '');
      reading = null;
      byId('save').disabled = false;
      byId('config').value = '';
      edited = false;
      try { showImport(GameConfig.pending(GameLaunch.scope)); }
      catch { edited = true; showImport(null); put('problem', 'Choose the config again.'); }
      settings.open(button.id === 'configChip' ? 'config' : 'general');
    };
  });
  document.querySelectorAll('[data-close]').forEach(button => {
    button.onclick = () => button.closest('dialog').close();
  });
  byId('options').onsubmit = event => {
    event.preventDefault();
    if (reading) return;
    try {
      const page = settings.choices();
      if (!page) return;
      saveSettings({name:byId('name').value.trim(), display:byId('screen').value,
        renderer:byId('graphics').value, preferExtended:byId('preferred').value === 'cod2x'}, edited ? draft : undefined, page);
      byId('settings').close();
      settings.trimDownloads();
    } catch (error) { put('problem', error.message); }
  };

  let selected = null, restoreSelection = null, page, refreshId = 0, renderTimer, measuring, listedRelay;
  let selectedByPlayer = false, activeInvite = null;
  const setup = byId('setup');
  let pendingAddress = null;
  const list = new LauncherServers(new CoD2GameTransport(), extended, message => {
    if (message !== undefined) {
      put('status', message);
      byId('refresh').disabled = message === 'Refreshing…';
    }
    if (!renderTimer) renderTimer = setTimeout(() => {
      renderTimer = null;
      render(true);
      if (pendingAddress) findAddress();
    }, 120);
  });

  function start(address, options = preferences) {
    if (address && !list.servers.has(address)) {
      put('notice', 'Refresh the server list before joining.');
      return;
    }
    if (address && list.servers.get(address).pending) {
      put('notice', 'Waiting for a fresh reply from this server.');
      return;
    }
    const useExtended = list.servers.get(address)?.extended ?? options.preferExtended;
    try { GameLaunch.launch(address, options, paired ? folder(useExtended) : '', listedRelay); }
    catch (error) { put('notice', error.message); }
  }
  byId('launch').onclick = () => start(null);
  byId('join').onclick = () => { if (selected) start(selected); };

  function showDetails(unavailable = false) {
    const server = !unavailable && (list.servers.get(selected) || list.unresolved.get(selected));
    byId('details').hidden = !server && !unavailable;
    byId('join').disabled = !server || server.pending;
    if (!server && !unavailable) return;
    byId('join').textContent = unavailable ? 'Unavailable' : server.pending ? 'Checking server…' :
      paired && server.extended === null ? '▶ Join with ' + editionName(preferences.preferExtended) : '▶ Join';
    put('address', selected);
    byId('scene').hidden = unavailable || !!server.unresolved;
    if (unavailable || server.unresolved) {
      const reason = list.unanswered.has(selected) ? 'No compatible reply' :
        list.servers.has(selected) ? 'No longer matches filters' : 'Server unavailable';
      put('hostname', unavailable ? reason : 'Waiting for reply…');
      put('map', '');
      byId('facts').replaceChildren();
      put('rosterCount', '–');
      put('roster', '');
      return;
    }
    put('hostname', server.name);
    put('map', mapName(server.map) + ' · ' + modeName(server.mode));
    byId('scene').src = art(server.map);
    const facts = byId('facts');
    facts.replaceChildren();
    for (const [label, value] of [
      ['Version', version(server)], ['Mod', server.mod || (server.pending ? '–' : 'None')],
      ['Access', requirements(server) || (server.pending ? '–' : 'Open')], ['Ping with relay', server.ping + ' ms'],
    ]) {
      const pair = make('div');
      pair.append(make('dt',label), make('dd',value));
      facts.append(pair);
    }
    put('rosterCount', (server.players ?? '–') + ' / ' + (server.capacity || '–'));
    const roster = byId('roster');
    roster.replaceChildren();
    if (!server.roster?.length) {
      roster.textContent = server.pending ? 'Waiting for roster…' :
        server.roster === null ? 'Roster unavailable.' : 'No players listed.';
    }
    for (const player of server.roster || []) {
      const row = make('div', player.name);
      row.append(make('span',player.score), make('span',player.ping));
      roster.append(row);
    }
  }

  function choose(address, automatic = false) {
    if (!automatic || selected !== address) selectedByPlayer = !automatic;
    if (!automatic || address === restoreSelection) restoreSelection = null;
    if (!automatic || selected !== address) list.prioritize(address);
    selected = address;
    showDetails();
    for (const row of byId('rows').children) {
      const current = row.dataset.address === address;
      if (row.firstChild.getAttribute('aria-pressed') === String(current)) continue;
      row.classList.toggle('current', current);
      row.firstChild.setAttribute('aria-pressed', String(current));
    }
  }

  function entry(server) {
    const {address} = server;
    const row = make('div');
    row.className = 'entry';
    row.dataset.address = address;
    const select = make('button');
    select.className = 'select';
    const image = make('img');
    image.alt = '';
    const label = make('span');
    label.append(make('b'), make('small'));
    select.append(image, label, make('span'), make('small'));
    select.onclick = () => choose(address);
    const star = make('button');
    star.className = 'star';
    star.onclick = () => {
      const next = new Set(favorites);
      if (next.has(address)) next.delete(address);
      else next.add(address);
      try {
        localStorage.setItem(GameLaunch.scope + 'favorites', JSON.stringify([...next]));
        if (next.has(address)) favorites.add(address);
        else favorites.delete(address);
        render();
      } catch { put('notice', 'Could not save your favorites.'); }
    };
    row.append(select, star);
    return row;
  }

  function updateEntry(row, server) {
    if (row.record === server) return;
    row.record = server;
    const [image, label, players, ping] = row.firstChild.children;
    image.style.visibility = server.unresolved ? 'hidden' : '';
    if (server.unresolved) {
      label.firstChild.textContent = server.address;
      label.lastChild.textContent = 'Waiting for reply…';
      players.textContent = ping.textContent = '–';
      row.lastChild.setAttribute('aria-label', 'Favorite ' + server.address);
      return;
    }
    image.src = art(server.map);
    const info = [mapName(server.map), modeName(server.mode),
      server.extended === null && !server.pending ? 'Version unknown' : version(server), server.mod, requirements(server)];
    label.firstChild.textContent = server.name;
    label.lastChild.textContent = info.filter(Boolean).join(' · ');
    players.textContent = (server.players ?? '–') + ' / ' + (server.capacity || '–');
    ping.textContent = server.ping + ' ms';
    row.lastChild.setAttribute('aria-label', 'Favorite ' + server.name);
  }

  // Bound initial DOM work even for an unusually large directory. Search
  // and saved lists still see all addresses before the first reply.
  const pageSize = 512;
  let visibleLimit = pageSize;
  byId('more').onclick = () => {
    visibleLimit += pageSize;
    render(true);
  };

  function render(updatingPings = false) {
    if (!page) return;
    const search = byId('search').value.toLowerCase().trim();
    const mode = byId('mode');
    const old = new Map(Array.from(byId('rows').children, row => [row.dataset.address, row]));
    const anchor = old.get(selected);
    // Later replies can move a confirmed row too. Follow a player's choice
    // only while visible, without scrolling away from the filters on entry.
    const follow = selectedByPlayer || (anchor?.record?.pending && window.scrollY > 0);
    const top = updatingPings && follow && anchor ? anchor.getBoundingClientRect().top : -1;
    const knownModes = new Set(Array.from(mode.options, o => o.value));
    const servers = [...list.servers.values()];
    if (!byId('refresh').disabled && mode.options.length > 1) {
      const current = new Set(servers.map(s => s.mode));
      for (const option of [...mode.options]) {
        if (option.value && !option.selected && !current.has(option.value)) option.remove();
      }
    }
    const versionFilter = paired && byId('versionFilter').value;
    const needsDetails = mode.value || versionFilter || byId('ping').value ||
      byId('open').checked || byId('active').checked || byId('public').checked;
    const inList = address => {
      if (page === 'favorites') return favorites.has(address);
      if (page !== 'recent') return true;
      // Jump back in supplies a complete saved address. Never substitute
      // another server that happens to contain it in its port or title.
      return recent.includes(search) ? address === search : recent.includes(address);
    };
    const rows = servers.filter(s => {
      if (s.mode && !knownModes.has(s.mode)) {
        mode.add(new Option(modeName(s.mode), s.mode));
        knownModes.add(s.mode);
      }
      if (!inList(s.address)) return false;
      if (mode.value && mode.value !== s.mode) return false;
      if (versionFilter && (s.extended === null || versionFilter !== folder(s.extended))) return false;
      if (byId('ping').value && s.ping >= Number(byId('ping').value)) return false;
      if (byId('open').checked && !hasRoom(s)) return false;
      if (byId('active').checked && !s.players) return false;
      if (byId('public').checked && s.locked) return false;
      return [s.name, s.address, s.mode, modeName(s.mode), s.map, mapName(s.map), s.mod]
        .some(value => value.toLowerCase().includes(search));
    });
    if (page !== 'recent') rows.sort((a,b) => a.ping-b.ping);
    let waiting = 0, hidden = 0;
    if (!needsDetails) {
      for (const [address, row] of list.unresolved) {
        if (!inList(address) || !address.includes(search)) continue;
        if (++waiting <= visibleLimit || address === selected || address === restoreSelection) rows.push(row);
        else hidden++;
      }
    }
    if (page === 'recent') rows.sort((a,b) => recent.indexOf(a.address)-recent.indexOf(b.address));
    put('count', rows.length ? String(rows.length + hidden) : '');
    byId('empty').hidden = rows.length > 0;
    byId('first').hidden = byId('refresh').disabled || list.servers.size > 0;
    const retry = activeInvite && !byId('first').hidden;
    put('first', retry ? 'Retry Join' : 'Refresh Server List');
    put('noServers', retry ? 'Couldn’t join ' + activeInvite.address :
      list.servers.size ? 'No matching servers' : byId('refresh').disabled ? 'Checking servers' : 'Find a server');
    const container = byId('rows');
    byId('more').hidden = !hidden;
    rows.forEach((s,i) => {
      const row = old.get(s.address) || entry(s);
      updateEntry(row, s);
      const favorite = favorites.has(s.address);
      if (row.lastChild.getAttribute('aria-pressed') !== String(favorite)) {
        row.lastChild.textContent = favorite ? '★' : '☆';
        row.lastChild.setAttribute('aria-pressed', String(favorite));
      }
      if (row !== container.children[i]) container.insertBefore(row,container.children[i] || null);
    });
    while (container.children.length > rows.length) container.lastChild.remove();
    const previous = selected;
    const restored = restoreSelection && rows.find(s => s.address === restoreSelection);
    const retained = rows.find(s => s.address === previous);
    // Never let an unanswered address displace a usable automatic choice.
    const first = rows.find(s => !s.unresolved);
    // A refresh can remove a server or change its filter match. Keep the
    // player's target until it returns or the player chooses a different one.
    if (updatingPings && selectedByPlayer && !retained) {
      showDetails(true);
      return;
    }
    choose(restored?.address || retained?.address || first?.address || null, true);
    // Keep a visible selection in view as its measured ping changes the sort.
    if (previous === selected && top >= 0 && top < window.innerHeight && anchor.isConnected) {
      const shift = anchor.getBoundingClientRect().top - top;
      if (shift) window.scrollBy(0, shift);
    }
  }

  function resetFilters() {
    for (const id of ['public','active','open']) byId(id).checked = false;
    for (const id of ['mode','versionFilter','ping']) byId(id).value = '';
    byId('search').value = '';
  }
  function stop(keepRows = false) {
    ++refreshId;
    activeInvite = null;
    setup.onclose = null;
    visibleLimit = pageSize;
    measuring?.abort();
    measuring = listedRelay = null;
    list.stop('Refresh to check listed servers through the relay.', keepRows);
    clearTimeout(renderTimer);
    renderTimer = null;
    if (keepRows) return;
    selected = restoreSelection = null;
    selectedByPlayer = false;
    byId('rows').replaceChildren();
    byId('details').hidden = true;
  }
  function priorityAddresses() {
    const saved = page === 'favorites' ? favorites : page === 'recent' ? recent : [...recent, ...favorites];
    return [pendingAddress, byId('search').value.trim(), restoreSelection || selected, ...saved];
  }

  function navigate(find = false) {
    // A link checks only its own server. Changing lists cancels that join
    // and follows the normal refresh preference for the new list.
    const entering = !page || activeInvite;
    let invite;
    try { invite = GameLaunch.invitation(location.hash); }
    catch (error) { put('notice',error.message); }
    if (invite) history.replaceState(null, '', '#servers');
    const tab = location.hash.slice(1);
    page = ['servers','favorites','recent'].includes(tab) ? tab : null;
    document.body.classList.toggle('listing', !!page);
    byId('homePage').hidden = !!page;
    byId('serverPage').hidden = !page;
    byId('homeTab').setAttribute('aria-current', page ? 'false' : 'page');
    byId('serversTab').setAttribute('aria-current', page ? 'page' : 'false');
    document.querySelectorAll('.tools a').forEach(a => a.setAttribute('aria-current', a.hash === location.hash ? 'page' : 'false'));
    if (!page) {
      if (byId('connect').open) byId('connect').close();
      stop();
    }
    else if (invite) refresh(invite);
    else if (find || (entering && settings.saved.autoRefresh)) refresh();
    else {
      if (activeInvite) stop();
      else if (byId('refresh').disabled) list.preferList(priorityAddresses());
      render();
    }
  }

  // Never leave an open walkthrough, even if a link was already resolving
  // when Setup opened. Recheck the latest invitation with the saved settings.
  function waitForSetup(invite) {
    stop();
    activeInvite = invite;
    setup.onclose = () => {
      if (setup.open) return;
      if (setup.returnValue === 'finish' && location.hash === '#servers') refresh(invite);
      else {
        stop();
        render();
      }
    };
  }

  async function refresh(invite) {
    if (invite && setup.open) return waitForSetup(invite);
    const previous = selected;
    stop(!invite && !activeInvite);
    activeInvite = invite;
    if (!invite) restoreSelection = previous;
    const id = refreshId;
    put('notice','');
    put('status','Refreshing…');
    byId('refresh').disabled = true;
    if (invite) byId('mode').options.length = 1;
    render(true);
    let relay = new URLSearchParams(location.search).get('relay');
    try {
      if (!relay) {
        measuring = new AbortController();
        relay = await GameLaunch.siteRelay(null,measuring.signal);
        if (id !== refreshId) return;
        measuring = null;
        listedRelay = relay;
      }
      if (!relay) {
        const directory = paired ? new URL('stock/game-data/', document.baseURI) : undefined;
        relay = (await HostedAssets.manifest(directory))?.relay;
      }
    } catch { /* The same error as an absent operator configuration. */ }
    if (id !== refreshId) return;
    if (relay) await list.refresh(relay, invite && {
      address:invite.address,
      join() {
        if (id !== refreshId) return;
        if (setup.open) return waitForSetup(invite);
        start(invite.address, invite.name ? {...preferences, name:invite.name} : preferences);
      },
    }, invite ? [] : priorityAddresses());
    else list.stop('No relay configured. You can still launch the game from Home.');
  }
  // Keep the address and optional name only for an explicit retry. The
  // toolbar refresh and list changes still cancel the invitation.
  byId('first').onclick = () => refresh(activeInvite);
  byId('refresh').onclick = () => refresh();
  byId('filters').onclick = () => {
    const choices = byId('choices');
    choices.hidden = !choices.hidden;
    byId('filters').setAttribute('aria-expanded', String(!choices.hidden));
  };
  byId('choices').onchange = () => render();
  byId('search').oninput = () => {
    render();
    // The directory queue only accepts exact addresses. Give a search
    // edited during refresh the same priority as one entered before it.
    if (!activeInvite && byId('refresh').disabled) list.preferList(priorityAddresses());
  };
  byId('direct').onclick = () => {
    put('missing','');
    byId('connect').showModal();
  };
  function cancelLookup() {
    pendingAddress = null;
    list.lookup = null;
    put('missing','');
  }
  byId('connect').onclose = byId('target').oninput = cancelLookup;
  byId('lookup').onsubmit = event => {
    event.preventDefault();
    pendingAddress = byId('target').value.trim();
    findAddress();
  };
  function findAddress() {
    const address = pendingAddress;
    if (!byId('connect').open || byId('target').value.trim() !== address) return cancelLookup();
    // Refresh can still be choosing a relay before the directory request.
    const resolving = !list.run && byId('refresh').disabled;
    const result = resolving && address ? 'checking' : list.checkAddress(address);
    if (result === 'checking') {
      if (byId('missing').textContent !== 'Checking server…') put('missing','Checking server…');
      return;
    }
    pendingAddress = null;
    if (result !== 'ready') {
      put('missing', result === 'unavailable'
        ? 'No compatible reply from this server. Refresh to try again.'
        : 'No matching server. Refresh the list and check the address.');
      return;
    }
    byId('connect').close();
    resetFilters();
    location.hash = 'servers';
    navigate();
    choose(address);
    byId('join').focus();
  }
  if (recent.length) put('greeting', 'Welcome back');
  byId('noHistory').hidden = recent.length > 0;
  for (const address of recent.slice(0,3)) {
    const row = make('div',address);
    const find = make('button','Find Server');
    find.onclick = () => {
      resetFilters();
      byId('search').value = address;
      location.hash = 'recent';
      navigate(true);
    };
    row.append(find);
    byId('historyList').append(row);
  }
  addEventListener('hashchange', () => navigate());
  addEventListener('pagehide', () => { page = null; stop(); });
  addEventListener('pageshow', event => {
    if (event.persisted) {
      navigate();
      settings.trimDownloads();
    }
  });
  navigate();
  settings.trimDownloads();
  launcherSetup({paired, preferences:() => preferences, saveSettings});
})();
