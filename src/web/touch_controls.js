/* Each finger owns its press until release, cancellation or a change of
 * screen. Only these fixed actions reach the command buffer. */
const TouchControls = (() => {
  const commands = {
    Forward:'+forward', Back:'+back', Left:'+moveleft', Right:'+moveright',
    Fire:'+attack', Aim:'toggleads', Jump:'+gostand', Crouch:'togglecrouch',
    Prone:'toggleprone', Frag:'+frag', Smoke:'+smoke', Reload:'+reload',
    Use:'+activate', Switch:'weapnext'
  };
  function press(command, name, down) {
    if (!Object.hasOwn(commands, name)) return;
    const action = commands[name];
    if (action.startsWith('+')) command((down ? action : '-' + action.slice(1)) + ' -1');
    else if (down) command(action);
  }
  function stick(x, y, radius) {
    const dead = radius * .24;
    return [x < -dead ? 'Left' : x > dead ? 'Right' : '',
            y < -dead ? 'Forward' : y > dead ? 'Back' : ''].filter(Boolean);
  }
  const clamp = (x, lo, hi) => Math.max(lo, Math.min(hi, x));
  function placement(saved, fallback) {
    if (!Array.isArray(saved) || saved.length !== 3 || !saved.every(Number.isFinite)) return [...fallback];
    return [clamp(saved[0], 0, 1), clamp(saved[1], 0, 1), clamp(saved[2], .8, 1.5)];
  }

  const defaults = {
    Move:[.13,.65,1], Fire:[.93,.44,1], Aim:[.80,.42,1], Jump:[.80,.62,1],
    Reload:[.93,.66,1], Crouch:[.75,.87,1], Prone:[.65,.87,1],
    Frag:[.25,.87,1], Smoke:[.35,.87,1], Switch:[.45,.87,1], Use:[.55,.87,1]
  };
  const upright = {
    Aim:[.64,.42], Fire:[.88,.44], Jump:[.64,.61], Reload:[.88,.63],
    Frag:[.24,.80], Smoke:[.50,.80], Switch:[.76,.80],
    Use:[.24,.91], Prone:[.50,.91], Crouch:[.76,.91]
  };
  // Older saves also contain every untouched default. Only adapt those
  // centres, keeping the player's button sizes and any positions they moved.
  function screenPosition(name, position, w, h) {
    const [x,y,size] = position;
    if (w < h && upright[name] && x === defaults[name][0] && y === defaults[name][1])
      return [...upright[name], size];
    return position;
  }

  function install({scope, canvas, module, command, accepts, signal}) {
    const key = scope + 'touchLayout';
    const layer = document.createElement('div');
    layer.id = 'touchPlay';
    layer.hidden = true;
    layer.innerHTML = `
      <button data-tool="menu">Menu</button><button data-tool="chat">Chat</button><button data-tool="edit">Edit</button>
      <div class="touchEdit" hidden>
        <span aria-live="polite"></span>
        <button data-tool="smaller" aria-label="Make smaller">−</button>
        <button data-tool="bigger" aria-label="Make larger">+</button>
        <button data-tool="reset">Reset</button><button data-tool="done">Done</button>
      </div>
      <div class="touchHint">Drag to look</div>`;
    const chat = document.createElement('form');
    chat.id = 'touchChat';
    chat.hidden = true;
    chat.innerHTML = '<input aria-label="Message to everyone" placeholder="Message to everyone" maxlength="120" autocomplete="off"><button>Send</button><button type="button">Cancel</button>';
    const back = document.createElement('button');
    back.id = 'touchBack';
    back.textContent = 'Back';
    back.onclick = () => {
      if (!accepts()) return;
      canvas.focus();
      module._cod2_web_escape();
    };
    document.body.append(layer, chat, back);
    const field = chat.querySelector('input');
    const bar = layer.querySelector('.touchEdit');
    const hint = layer.querySelector('.touchHint');
    const buttons = new Map(), fingers = new Map();
    let saved = {}, selected, editing = false, first = true, playing = false;
    try { saved = JSON.parse(localStorage.getItem(key)) || {}; } catch { /* Use defaults. */ }
    for (const [name, fallback] of Object.entries(defaults)) {
      const button = document.createElement('button');
      button.dataset.action = button.textContent = name;
      layer.append(button);
      buttons.set(name, {button, position:placement(saved[name], fallback)});
    }
    function layout() {
      if (layer.hidden) return;
      const {clientWidth:w, clientHeight:h} = layer;
      for (const [name, {button, position}] of buttons) {
        const [x,y,size] = screenPosition(name, position, w, h);
        const diameter = name === 'Move' ? 116 : name === 'Fire' ? 76 : 48;
        const height = Math.max(44, diameter * size * Math.min(1, h / 340));
        button.style.height = height + 'px';
        button.style.minWidth = height + 'px';
        const half = button.offsetWidth / 2 + 3;
        button.style.left = clamp(w*x, half, w-half) + 'px';
        button.style.top = clamp(h*y, 54+height/2, h-height/2-3) + 'px';
      }
      if (editing) bar.querySelector('span').textContent = selected + ' ' + Math.round(buttons.get(selected).position[2]*100) + '%';
    }
    function edit(on) {
      editing = on;
      selected = 'Fire';
      layer.classList.toggle('editing', on);
      bar.hidden = !on;
      hint.textContent = on ? 'Drag a control to move it' : '';
      for (const [name, {button}] of buttons) button.classList.toggle('selected', on && name === selected);
      layout();
    }
    function directions(finger, next) {
      for (const name of finger.held) if (!next.includes(name)) press(command, name, false);
      for (const name of next) if (!finger.held.includes(name)) press(command, name, true);
      finger.held = next;
    }
    function release(id) {
      const finger = fingers.get(id);
      if (!finger) return;
      directions(finger, []);
      finger.button?.classList.remove('held');
      fingers.delete(id);
    }
    function clear() { for (const id of fingers.keys()) release(id); }
    function move(event) {
      const f = fingers.get(event.pointerId);
      if (!f) return;
      const dx = event.clientX - f.x, dy = event.clientY - f.y;
      if (editing) {
        if (!f.button) return;
        const item = buttons.get(f.name);
        const {clientWidth:w, clientHeight:h} = layer;
        const [x,y] = screenPosition(f.name, item.position, w, h);
        item.position[0] = clamp(x + dx/w, 0, 1);
        item.position[1] = clamp(y + dy/h, 0, 1);
        layout();
      } else if (f.name === 'Move') {
        directions(f, stick(dx, dy, f.button.offsetWidth/2));
        return;
      } else if (!f.button || f.name === 'Fire') {
        const x = Math.round(dx*3), y = Math.round(dy*3);
        if (x || y) module._cod2_web_touch_motion(x, y);
      }
      f.x = event.clientX;
      f.y = event.clientY;
    }
    function down(event) {
      if (!accepts() || !playing || event.target.closest('[data-tool],.touchEdit')) return;
      event.preventDefault();
      const button = event.target.closest('[data-action]');
      const name = button?.dataset.action;
      if ([...fingers.values()].some(f => f.name === name)) return;
      layer.setPointerCapture(event.pointerId);
      const f = {button, name, x:event.clientX, y:event.clientY, held:[]};
      fingers.set(event.pointerId, f);
      if (editing) {
        if (!button) return;
        buttons.get(selected).button.classList.remove('selected');
        selected = name;
        button.classList.add('selected');
        layout();
      } else if (button) {
        button.classList.add('held');
        if (name !== 'Move') directions(f, [name]);
      }
    }
    layer.addEventListener('pointerdown', down);
    layer.addEventListener('pointermove', move);
    for (const type of ['pointerup','pointercancel','lostpointercapture'])
      layer.addEventListener(type, event => release(event.pointerId));
    layer.addEventListener('contextmenu', event => event.preventDefault());
    layer.addEventListener('click', event => {
      const tool = event.target.dataset.tool;
      if (!tool || !accepts()) return;
      clear();
      if (tool === 'menu') module._cod2_web_escape();
      if (tool === 'chat') {
        back.hidden = true;
        chat.hidden = false;
        field.focus();
        command('chatmodepublic');
        return;
      }
      if (tool === 'edit') edit(true);
      if (tool === 'reset') for (const [name,item] of buttons) item.position = [...defaults[name]];
      if (tool === 'smaller' || tool === 'bigger') {
        const pos = buttons.get(selected).position;
        pos[2] = clamp(pos[2] + (tool === 'bigger' ? .1 : -.1), .8, 1.5);
      }
      if (tool === 'done') {
        const positions = Object.fromEntries([...buttons].map(([name,item]) => [name,item.position]));
        try { localStorage.setItem(key, JSON.stringify(positions)); } catch { /* This game only. */ }
        edit(false);
      }
      layout();
      canvas.focus();
    });
    function closeChat() {
      chat.hidden = true;
      back.hidden = playing;
      field.value = '';
      canvas.focus();
    }
    chat.onsubmit = event => {
      event.preventDefault();
      if (playing) return; // Wait for the worker to open chat.
      for (const c of field.value) module._cod2_web_touch_chat(c.codePointAt(0));
      module._cod2_web_touch_chat(13);
      closeChat();
    };
    chat.querySelector('button[type=button]').onclick = () => { module._cod2_web_escape(); closeChat(); };
    for (const type of ['keydown','keyup','keypress']) chat.addEventListener(type, event => event.stopPropagation());

    // SDL can also turn a touch into a mouse press. Present just one mouse
    // stream in menus, positioning the cursor before pressing the button.
    let menuFinger = null;
    const mouse = (type,event) => canvas.dispatchEvent(new MouseEvent(type, {
      bubbles:true, cancelable:true, clientX:event.clientX, clientY:event.clientY, button:0, buttons:type === 'mouseup' ? 0 : 1
    }));
    for (const type of ['touchstart','touchend','touchmove','touchcancel'])
      canvas.addEventListener(type, event => {
        if (!accepts()) return;
        event.preventDefault();
        event.stopImmediatePropagation();
      }, {capture:true, passive:false, signal});
    canvas.style.touchAction = 'none';
    canvas.addEventListener('pointerdown', event => {
      if (event.pointerType !== 'touch' || playing || menuFinger !== null || !accepts()) return;
      event.preventDefault();
      canvas.focus();
      menuFinger = event.pointerId;
      canvas.setPointerCapture(menuFinger);
      mouse('mousemove',event);
      mouse('mousedown',event);
    }, {signal});
    canvas.addEventListener('pointermove', event => {
      if (event.pointerId === menuFinger && !playing) mouse('mousemove',event);
    }, {signal});
    for (const type of ['pointerup','pointercancel','lostpointercapture'])
      canvas.addEventListener(type, event => {
        if (event.pointerId !== menuFinger) return;
        menuFinger = null;
        mouse('mouseup',event);
      }, {signal});
    window.addEventListener('blur', clear, {signal});
    window.addEventListener('resize', () => { clear(); layout(); }, {signal});
    document.addEventListener('visibilitychange', clear, {signal});
    signal.addEventListener('abort', () => { clear(); layer.remove(); chat.remove(); back.remove(); });
    return wanted => {
      if (playing === wanted) return;
      playing = wanted;
      clear();
      if (wanted && !chat.hidden) closeChat();
      layer.hidden = !wanted;
      back.hidden = wanted || !chat.hidden;
      if (wanted && first) {
        first = false;
        setTimeout(() => { if (!editing) hint.textContent = ''; }, 4500);
      }
      layout();
    };
  }
  return {install, press, stick, placement, defaults, screenPosition};
})();
