import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/touch_controls.js', import.meta.url), 'utf8');
const touch = runInNewContext(source + '\nTouchControls');

test('touch movement has a dead zone and works diagonally', () => {
  for (const [dx,dy,want] of [[5,5,[]],[20,-20,['Right','Forward']],[-20,20,['Left','Back']],[0,20,['Back']]])
    assert.deepEqual([...touch.stick(dx,dy,50)], want);
});

test('hold actions send matched edges, toggles fire once, text never supplies commands', () => {
  const commands = [];
  for (const name of ['Fire','Jump','Aim','Switch','Frag','Smoke','Forward','Use','Reload','Prone','Crouch',';quit','constructor','__proto__'])
    for (const down of [true,false]) touch.press(line => commands.push(line), name, down);
  assert.deepEqual(commands, ['+attack -1','-attack -1','+gostand -1','-gostand -1','toggleads','weapnext',
    '+frag -1','-frag -1','+smoke -1','-smoke -1','+forward -1','-forward -1','+activate -1','-activate -1',
    '+reload -1','-reload -1','toggleprone','togglecrouch']);
});

test('saved touch positions stay on screen and Reset retains its original coordinates', () => {
  const defaults = [.8,.45,1];
  for (const broken of [null, [], ['.1',2,3], [1,2,Infinity], {}, [0,0]]) {
    const next = touch.placement(broken,defaults);
    assert.deepEqual([...next],defaults);
    next[0] = 0;
    assert.equal(defaults[0],.8);
  }
  assert.deepEqual([...touch.placement([-9,2,6],defaults)],[0,1,1.5]);
  assert.deepEqual([...touch.placement([.4,.8,-1],defaults)],[.4,.8,.8]);
});

test('defaults clear one another upright and sideways, including after saving the layout', () => {
  const widths = {Move:116,Fire:76,Aim:48,Jump:55,Reload:63,Crouch:66,Prone:57,Frag:48,Smoke:63,Switch:63,Use:48};
  for (const [w,h] of [[412,780],[440,796],[832,310],[915,412]]) {
    const boxes = [];
    for (const [name,width] of Object.entries(widths)) {
      const original = touch.defaults[name];
      const saved = touch.placement([...original],original);
      const [x,y] = touch.screenPosition(name,saved,w,h);
      if (w>h) assert.deepEqual([x,y],[original[0],original[1]]);
      const height = name==='Move' || name==='Fire' ? width : 48;
      for (const b of boxes)
        assert(Math.abs(x-b.x)*w >= (width+b.width)/2 || Math.abs(y-b.y)*h >= (height+b.height)/2,
          name+' overlaps '+b.name+' at '+w);
      boxes.push({x,y,width,height,name});
    }
    assert.deepEqual([...touch.screenPosition('Smoke',[.23,.56,1.1],w,h)],[.23,.56,1.1]);
  }
});
