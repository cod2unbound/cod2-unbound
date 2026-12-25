/* Import data from a player-selected multiplayer config. Rebuild accepted
 * settings and bindings from known names. Never execute or store the file. */
const GameConfig = (() => {
  // What a new profile starts with here: the picture at the size of the page, and full textures. The game's first run
  // and the launcher's New Loadout both take it from this list.
  const firstRun = Object.freeze({r_fullscreen:'0', r_mode:'Native', r_picmip_manual:'1',
                                  r_picmip:'0', r_picmip_bump:'0', r_picmip_spec:'0'});

  const variables = new Map();
  function register(kind, names) {
    for (const name of names.trim().split(/\s+/)) variables.set(name.toLowerCase(), {kind, name});
  }

  // Editable archived player controls in the launcher catalog. Server options,
  // identity, free-form strings, file locations and downloads stay outside it.
  register('bool', `
    cg_blood cg_brass cg_descriptiveText cg_drawBreathHint cg_drawCrosshair cg_drawCrosshairNames
    cg_drawLagometer cg_drawMantleHint cg_drawSnapshot cg_drawTurretCrosshair m_rawinput
    cg_hudCompassSpringyPointers cg_hudStanceHintPrints cg_marks cg_noTaunt cg_predictItems
    cg_subtitles cg_teamChatsOnly cl_freelook con_minicon fx_sort hud_enable in_rawmouse m_filter
    r_depthPrepassModels r_distortion r_drawSun r_filmTweakEnable r_fullscreen r_glow r_inGameVideo
    r_picmip_manual r_swapInterval r_zFeather sc_enable snd_stereo snd_touchStreamFilesOnLoad
    ui_browserShowDedicated ui_browserShowEmpty ui_browserShowFull ui_browserShowNoPassword
    ui_browserShowPassword ui_browserShowPure voice_deadChat voice_global voice_localEcho
    winvoice_mic_mute`);
  register('float', `
    cg_centerPrintY cg_connectionIconSize cg_gameMessageOffsetX cg_gameMessageOffsetY
    cg_gameMessageScale cg_headIconMinScreenRadius cg_hudCompassMaxRange cg_hudCompassMinRadius
    cg_hudCompassMinRange cg_hudCompassSize cg_hudDamageIconHeight cg_hudDamageIconOffset
    cg_hudDamageIconWidth cg_hudGrenadeIconHeight cg_hudGrenadeIconOffset cg_hudGrenadeIconWidth
    cg_hudGrenadePointerHeight cg_hudGrenadePointerWidth cg_hudObjectiveMaxRange
    cg_hudObjectiveMinAlpha cg_hudObjectiveMinHeight cg_hudProneY cg_scriptIconSize
    cg_subtitleMinTime cg_voiceIconSize cg_youInKillCamSize cl_mouseAccel cl_pitchspeed cl_yawspeed
    con_minicontime hud_fade_ammodisplay hud_fade_compass hud_fade_healthbar hud_fade_offhand
    hud_fade_stance hud_fadeout_speed hud_flash_period_offhand hud_flash_time_offhand
    hud_health_pulserate_critical hud_health_pulserate_injured hud_health_startpulse_critical
    hud_health_startpulse_injured input_viewSensitivity m_forward m_pitch m_side m_yaw
    r_filmTweakBrightness r_filmTweakContrast r_filmTweakGamma r_filmTweakSaturation
    r_filmTweakSkySaturation r_gamma r_lodScale r_polygonOffsetBias r_polygonOffsetScale
    r_portalBevels r_railCoreWidth sensitivity sensitivity_MG snd_volume winvoice_mic_reclevel
    winvoice_mic_scaler`);
  register('int', `
    cg_chatHeight cg_chatTime cg_cursorHints cg_gameBoldMessageWidth cg_gameMessageWidth
    cg_hintFadeTime cg_hudDamageIconTime cg_marksLimit cg_scoreboardBannerHeight
    cg_scoreboardItemHeight cg_scoreboardScrollStep cg_subtitleCharHeight cg_subtitlePosX
    cg_subtitlePosY cg_subtitleWidthStandard cg_subtitleWidthWidescreen cg_viewsize
    cg_voiceSpriteTime cg_weaponCycleDelay cl_maxpackets cl_maxPing cl_packetdup com_maxfps
    con_miniconlines hud_deathQuoteFadeTime m_rinput r_aaSamples r_anisotropy r_dlightLimit
    r_overbrightBits r_picmip r_picmip_bump r_picmip_spec rate snaps snd_bits snd_khz
    ui_browserFriendlyfire ui_browserKillcam ui_browserMod ui_browserShowPunkBuster ui_netSource ui_joinGametype`);
  register('vec2', `
    cg_hudChatPosition cg_hudGrenadePointerPivot cg_hudSayPosition`);
  register('vec4', `
    con_inputBoxColor con_inputHintBoxColor con_outputBarColor con_outputSliderColor
    con_outputWindowColor`);
  register('vec3', `
    r_filmTweakColor r_filmTweakDarkTint r_filmTweakLightTint`);
  const actions = new Set(`
    +lookup +lookdown +mlook centerview +scores +activate screenshotjpeg +forward +back +moveleft
    +moveright +leanleft +leanright +gostand gocrouch goprone +moveup lowerstance raisestance
    togglecrouch toggleprone +movedown +prone +left +right +strafe +attack toggleads +speed weapnext
    +reload +frag +smoke +binoculars +melee_breath +melee +holdbreath +talk chatmodepublic
    chatmodeteam mp_quickmessage
    `.trim().split(/\s+/));
  actions.add('vote yes');
  actions.add('vote no');
  actions.add('openscriptmenu ingame changeweapon');

  const menus = new Map([
    ['cg_drawFPS', ['off','simple','verbose','time']],
    ['r_aaAlpha', ['off','dither (fast)','supersample (nice)']],
    ['r_aspectRatio', ['auto','standard','wide 16:10','wide 16:9']],
    ['r_rendererPreference', ['none','dx7','dx9']],
    ['r_textureMode', ['nearest','linear','bilinear','trilinear','anisotropic']],
  ]);
  for (const name of menus.keys()) register('enum',name);
  register('resolution','r_mode');

  // The mode list includes All and up to 31 entries supplied by the game
  // and mods. The engine checks the actual list when loading the menu.
  const ranges = new Map([
    ['ui_netSource',[0,2]], ['ui_joinGametype',[0,31]],
    ['ui_browserMod',[-1,1]], ['ui_browserFriendlyfire',[-1,3]],
    ['ui_browserKillcam',[-1,1]], ['ui_browserShowPunkBuster',[-1,1]],
  ]);

  function accepted({kind, name}, value) {
    if (kind === 'enum') return menus.get(name).includes(value.toLowerCase());
    if (kind === 'resolution') return /^(native|\d{3,5}x\d{3,5})$/i.test(value);
    if (kind === 'bool') return /^[01]$/.test(value);
    if (kind === 'int') {
      const [min,max] = ranges.get(name) || [-2147483648,2147483647];
      return /^-?\d{1,10}$/.test(value) && +value >= min && +value <= max;
    }
    const parts = value.split(/\s+/);
    const count = kind === 'float' ? 1 : Number(kind.slice(3));
    return parts.length === count && parts.every(n =>
      n.length <= 18 && /^-?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?$/i.test(n) &&
      Number.isFinite(Math.fround(Number(n))));
  }

  const keys = new Set((
    'tab enter escape space backspace upArrow downArrow leftArrow rightArrow alt ctrl shift ins del ' +
    'pgdn pgup home end pause capslock semicolon mwheelup mwheeldown kp_home kp_uparrow kp_pgup ' +
    'kp_leftarrow kp_5 kp_rightarrow kp_end kp_downarrow kp_pgdn kp_enter kp_ins kp_del kp_slash ' +
    'kp_minus kp_plus kp_numlock kp_star kp_equals command ' +
    '181 191 223 224 225 228 229 230 231 232 233 236 241 242 243 246 248 249 250 252'
  ).toLowerCase().split(' '));
  function keyName(key) {
    if (keys.has(key) || /^(?:[a-z0-9.,'/=+_\[\]-]|mouse[1-5]|f[1-9]|f1[0-5]|aux(?:[1-9]|1[0-6])|0x[0-9a-f]{2})$/.test(key))
      return key;
    // Key_WriteBindings emits punctuation literally, except for double
    // quotes and semicolons. Use the engine's hex spelling on import.
    if (/^[!-~]$/.test(key) && key !== '"' && key !== ';')
      return '0x' + key.charCodeAt(0).toString(16);
    return null;
  }

  function parse(text) {
    if (typeof text !== 'string' || text.length > 1024 * 1024 || text.includes('\0'))
      throw Error('Choose a text config under 1 MB.');
    const settings = new Map(), bindings = new Map();
    let reset = false, missedBind = false, omitted = 0;
    for (const raw of text.split(/[\r\n]+/)) {
      const line = raw.trim();
      if (!line || line.startsWith('//')) continue;
      if (/^unbindall$/i.test(line)) { bindings.clear(); reset = true; continue; }
      const match = /^(seta?|bind)\s+([^\s"]+)\s+(?:"([^"]*)"|([^\s"]+))$/i.exec(line);
      if (match) {
        const key = match[2].toLowerCase();
        const value = (match[3] ?? match[4]).trim().replace(/\s+/g,' ');
        if (match[1].toLowerCase() === 'bind') {
          const action = value.toLowerCase();
          const name = keyName(key);
          if (name && actions.has(action)) {
            // Different key spellings can address the same engine key.
            // Keep the last occurrence in command order.
            bindings.delete(name);
            bindings.set(name, action);
            continue;
          }
        } else {
          const variable = variables.get(key);
          if (variable && accepted(variable,value)) {
            settings.set(variable.name,value);
            continue;
          }
        }
      }
      if (/^bind\b/i.test(line)) missedBind = true;
      omitted++;
    }
    if (!settings.size && !bindings.size) throw Error('No supported player settings or key bindings found.');
    const output = [];
    // A partial import must not clear controls we could not reconstruct.
    if (reset && bindings.size && !missedBind) output.push('unbindall');
    else if (reset) omitted++;
    for (const [name,value] of settings) output.push('seta ' + name + ' "' + value + '"');
    for (const [key,action] of bindings) output.push('bind ' + key + ' "' + action + '"');
    const script = output.join('\n') + '\n';
    if (script.length >= 32768) throw Error('Too many settings for one import.');
    return {script, settings:settings.size, bindings:bindings.size, omitted};
  }

  // The launcher stores only canonical lines with its preferences. Recheck
  // them under the player-home lock before handing anything to the engine.
  function pending(scope) {
    const key = scope + 'preferences';
    const record = JSON.parse(localStorage.getItem(key) || '{}');
    if (!record.pending) return null;
    const parsed = parse(record.pending);
    if (parsed.script !== record.pending) throw Error('Choose the config again in Settings.');
    return {
      ...parsed,
      applied() {
        const current = JSON.parse(localStorage.getItem(key) || '{}');
        if (current.pending !== parsed.script) return;
        delete current.pending;
        localStorage.setItem(key, JSON.stringify(current));
      },
    };
  }

  async function read(file) {
    if (file.size > 1024 * 1024) throw Error('Choose a config under 1 MB.');
    return parse(await file.text());
  }

  const count = (n, noun) => n + ' ' + noun + (n === 1 ? '' : 's');
  function summary(draft) {
    return count(draft.settings, 'setting') + ' and ' + count(draft.bindings, 'key binding') + '.' +
      (draft.omitted ? ' ' + count(draft.omitted, 'line') + (draft.omitted === 1 ? ' is' : ' are') +
        ' left out, such as names and passwords.' : '') + (draft.script.startsWith('unbindall') ?
      ' This file replaces all your key bindings.' : ' Your other key bindings stay.');
  }

  return {firstRun, parse, pending, read, summary};
})();
