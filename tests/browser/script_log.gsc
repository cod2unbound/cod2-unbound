#using_animtree("tree");

main()
{
	level.steps = 0;
	numbers();
	texts();
	vectors();
	truth();
	arrays();
	fields();
	switches();
	loops();
	calls();
	game["round"] = 7;
	game["name"] = "dm";
	log("game", game["round"], game["name"], game.size);
	anim.kept = 5;
	anim.kept++;
	anim.list["a"] = 1;
	log("anim", anim.kept, anim.list["a"], isdefined(anim.none));
	anim.kept = undefined;
	log("anim cleared", isdefined(anim.kept));
	a = anim; a.kept = 6;
	log("anim value", anim.kept, a == anim, a);
	walk = %walk; log("animation", walk, isdefined(walk), #animtree);
	thread events();
	thread waits();
	errors();
	callerrors();
	eventerrors();
	log("main done");
}

numbers()
{
	zero = 0; byte = 200; negbyte = -200; short = 60000; negshort = -60000; big = 2000000000; neg = -2147483647;
	log("constants", zero, byte, negbyte, short, negshort, big, neg);
	a = 17; b = 5; f = 2.5; g = -0.1;
	log("int", a + b, a - b, a * b, a / b, a % b, a << 3, a >> 1, neg >> 4, a | b, a ^ b, a & b, ~a);
	log("float", f + g, f - g, f * g, f / g, f / 3.0, 1.0 / 3.0, 100000000.0 * 100000000.0);
	log("mixed", a + f, a - f, a * f, a / f, f / a);
	log("wrap", big + big, big * 3, neg - 2, neg * neg);
	log("compare", a < b, a > b, a <= b, a >= b, a == b, a != b, f < a, f >= a, f == 2.5, a == 17.0);
	a++; a++; b--;
	log("steps", a, b);
	a += 3; b -= 10; f *= 2; f /= 4; a %= 7; b |= 1; b &= 254; b ^= 15; big >>= 3; short <<= 2;
	log("assign", a, b, f, big, short);
	log("minus", 0 - a, -5 * b, -1 * f);
	log("folded", 3 + 4 * 5, 10 / 4, 10 / 4.0, 7 % 4, 1 << 10, (0, 0, 10) + (1, 2, 3), (5, 6, 7) - (1, 1, 1));
}

texts()
{
	s = "Hello";
	log("text", s + " world", s.size, s[0], s[4], s + 5, 5 + s, s + 2.5, s + 100000000.0, s + 0.000012345, s + (1, 2.5, -3));
	log("equal", s == "Hello", s == "hello", s != "x", "" == "", s == "" + 5);
	log("localized", &"MPUI_CLICK", &"A" == &"A");
	long = "0123456789abcdef";
	for (i = 0; i < 8; i++)
		long = long + long;
	log("long", long.size, long[4095]);
	longer = long + long;
	log("8191", longer.size);
	path = "maps/mp/test";
	log("path", path, "tab\tquote\"back\\slash");
}

vectors()
{
	v = (1, 2, 3); w = (0.5, -1, 100.25); x = 4;
	log("vector", v, v + w, v - w, v * w, v[0], v[1], v[2], (x, x + 1, x * 0.1));
	log("equal", v == (1, 2, 3), v != w);
}

truth()
{
	t = true; f = false; s = 0.0;
	log("not", !t, !f, !s, !5);
	log("and or", t && f, t || f, f || s, t && 7);
	if (say("left", 0) && say("right", 1)) log("wrong");
	if (say("left", 1) || say("right", 1)) log("short way");
	if (!say("only", 0)) log("not taken");
	u = undefined;
	log("defined", isdefined(u), isdefined(t), isdefined(level.steps), isdefined(level.nothing), isdefined(self), isdefined(self.nothing));
}

say(name, value) { log("say", name, value); return value; }

arrays()
{
	list = [];
	log("empty", list.size);
	for (i = 0; i < 10; i++) list[i] = i * i;
	list[-5] = "minus"; list["key"] = "text"; list["other"] = (1, 1, 1);
	log("list", list.size, list[0], list[9], list[-5], list["key"], list["other"], isdefined(list[77]));
	copy = list;
	copy[0] = "changed"; copy["key"] = undefined;
	log("copy", list[0], copy[0], list.size, copy.size, isdefined(copy["key"]));
	deep["a"]["b"]["c"] = 1; deep["a"]["b"]["d"] = 2; deep["a"]["x"] = 3;
	deep["a"]["b"]["c"]++;
	inner = deep["a"]; inner["b"]["c"] = 9;
	log("deep", deep["a"]["b"]["c"], deep["a"]["b"].size, inner["b"]["c"], deep["a"].size);
	level.table["one"][2] = "level"; level.table["one"][3] = 4;
	log("level", level.table["one"][2], level.table.size, level.table["one"].size);
	list[3] += 100; list[4]--; list["key"] += "more";
	log("assign", list[3], list[4], list["key"]);
	keys(list);
	level.table = undefined;
	log("cleared", isdefined(level.table));
	a = 1; b = 2; c = 3; d = 4; e = 5; f = 6; g = 7; h = 8;
	many["q"] = a; other[0] = h; list2 = other;
	log("many", a, b, c, d, e, f, g, h, many["q"], other[0], list2[0]);
}

keys(list)
{
	list = sorted(list);
	log("sorted", list.size, list[0], list[1], list[2]);
}

fields()
{
	ent = entity(17); other = entity(18);
	ent.count = 5; ent.count++; ent.count += 10; ent.count--;
	ent.label = "name"; ent.origin = (1, 2, 3); ent.own = "script field"; ent.own2["k"] = 5;
	log("entity", ent.count, ent.label, ent.origin, ent.own, ent.own2["k"], ent.parts[0], ent.parts[2], ent.parts.size, isdefined(ent.nothing));
	log("same", ent == entity(17), ent == other, ent != other);
	ent.own = undefined;
	log("undefined", isdefined(ent.own));
	ent method0(); ent method(1); ent method(1, "two"); ent method(1, "two", (3, 3, 3)); ent method(1, 2, 3, 4);
	ent method(1, 2, 3, 4, 5); ent method(1, 2, 3, 4, 5, 6, 7);
	log("result", ent method(5));
	ent within(4);
	level.box = spawnstruct();
	level.box.inside = 3; level.box.next = spawnstruct(); level.box.next.inside = "deep"; level.box.next.inside += "er";
	level.box.list[3] = 5; level.box.list[3]++;
	log("struct", level.box.inside, level.box.next.inside, level.box.list[3], isdefined(level.box.none));
	box = level.box; box.inside--;
	log("shared", level.box.inside);
	level.kept = 3; level.kept++; level.kept -= 10; level.kept *= 2;
	log("level field", level.kept);
}

within(n)
{
	self.mine = n; self.mine++; self.mine += 2; self.mylist["x"] = 1; self.mylist["x"]++;
	log("self", self.mine, self.mylist["x"], self.count, isdefined(self.mine), isdefined(self.none), self.origin[1]);
	self.mine = undefined; self.mylist = undefined;
	self thread withinthread(n, "threaded");
	self [[ ::withinthread ]](n, "pointer");
	self thread [[ ::withinthread ]](n, "thread pointer");
}

withinthread(n, how) { log("self call", how, n, self.count, isdefined(self)); }

switches()
{
	for (i = -1; i < 5; i++) {
		switch (i) {
		case 0: log("zero"); break;
		case 1: log("one, falls");
		case 2: log("two"); break;
		case 3: continue;
		default: log("default", i); break;
		}
		log("after", i);
	}
	names = []; names[0] = "a"; names[1] = "b"; names[2] = "zzz";
	for (i = 0; i < names.size; i++) {
		switch (names[i]) {
		case "a": log("case a"); break;
		case "b": case "c": log("case b or c"); break;
		}
	}
	switch (99) { case 1: log("no"); }
	switch (100000) { case 100000: log("a large case"); break; default: log("missed"); break; }
}

loops()
{
	n = 0; while (n < 5) { n++; if (n == 2) continue; if (n == 4) break; log("while", n); }
	for (;;) { n++; if (n > 8) break; }
	for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) { if (j == i) continue; made = i * 10 + j; log("nested", made); }
	sum = 0; for (i = 0; i < 20000; i++) sum += i % 7;
	log("sum", sum, n);
	if (n > 100) x = 1; else if (n > 8) x = 2; else x = 3;
	log("else", x);
}

calls()
{
	log("return", twice(21), nothing(), isdefined(nothing()));
	f = ::twice;
	log("pointer", [[ f ]](4), [[ ::twice ]](5), f == ::twice);
	level.f = ::twice; log("level pointer", [[ level.f ]](6));
	log("missing", isdefined(missing(1)), missing(1, 2, 3));
	log("recursion", fact(10), depth(25));
	thread twice(1); thread [[ f ]](2);
	parameters(1, "a", (0, 0, 1)); parameters();
	same(1, 2); same(1); same(); between(1, 2, 3); between(1, 2); between();
	other::outside(3);
	log("outside", other::outside(4), [[ other::outside ]](5));
	log("host calls script", nested(6));
	b0(); b(1); b(1, 2); b(1, 2, 3); b(1, 2, 3, 4); b(1, 2, 3, 4, 5); b(1, 2, 3, 4, 5, 6, 7, 8, 9);
}

twice(n) { return n * 2; }
nothing() { }
missing(a, b, c) { if (!isdefined(b)) return undefined; return c; }
fact(n) { if (n < 2) return 1; return n * fact(n - 1); }
depth(n) { if (n == 0) return 0; return 1 + depth(n - 1); }
parameters(a, b, c) { log("parameters", isdefined(a), isdefined(b), isdefined(c)); a = 5; log(a); }
same(a, a) { log("same name", isdefined(a)); a = 7; log(a); }
between(a, b, a) { log("name again", isdefined(a), isdefined(b)); a = 8; b = 9; log(a, b); }

events()
{
	level thread listener("first", "go");
	level thread listener("second", "go");
	level thread ended();
	level thread matcher();
	ent = entity(17);
	ent thread selfwait();
	level thread values();
	wait 0.05;
	level notify("go", 5, "text", (1, 2, 3));
	level notify("match", "wrong", 1);
	level notify("match", "right", 2);
	ent notify("mine", ent);
	level notify("empty");
	wait 0.05;
	level notify("stop");
	level notify("go", 6);
	level notify("nobody");
	n = 3; name = "built" + n;
	level thread listener("third", name);
	level notify(name, 1);
	level.sender = "late";
	thread later();
	level waittill("late", who);
	log("late", who);
	hostnotify(17);
	level notify("done");
}

listener(who, name) { self waittill(name, a, b, c); log("heard", who, name, a, b, c); }
later() { waittillframeend; log("frame end"); level notify("late", "sender"); }
values() { for (i = 0; i < 3; i++) { level waittill("go", n); log("value", n); } }

ended()
{
	level endon("stop");
	level endon("never");
	for (i = 0; ; i++) { log("running", i); wait 0.05; }
}

matcher() { level waittillmatch("match", "right"); log("matched"); level waittill("empty"); log("empty"); }
selfwait() { self endon("death"); self waittill("mine", other); log("mine", other == self); self waittill("host", n, t); log("host", n, t); }

waits()
{
	log("wait start", gettime());
	wait 0; log("wait 0", gettime());
	wait 0.05; log("wait 0.05", gettime());
	wait 0.12; log("wait 0.12", gettime());
	wait 1; log("wait 1", gettime());
	n = 0.25; wait n; log("wait n", gettime());
	wait n * 2 + 0.01; log("wait more", gettime());
	waittillframeend; log("frame end", gettime());
	for (i = 0; i < 40; i++) thread sleeper(i, 0.05 * (i % 5));
	wait 0.5;
	many = [];
	for (i = 0; i < 60; i++) many[i] = "x" + i;
	a = 1; b = "two"; c = (3, 3, 3); d = 4.5; e = level; f = ::twice;
	keep = 100 + slow(3) + many.size;
	log("kept over a wait", keep, a, b, c, d, e == level, [[ f ]](2), many[59]);
}

slow(n) { wait 0.1; return n; }
sleeper(i, time) { wait time; level.steps++; if (i % 8 == 0) log("slept", i, level.steps); }

errors()
{
	u = undefined; s = "text"; i = 5; v = (1, 2, 3); ent = entity(17); list[0] = 1;
	log("divide");		a = i / 0; log(isdefined(a)); a = i % 0; log(isdefined(a)); a = v[0] / 0.0; log(isdefined(a)); a = v / 0; log(isdefined(a)); a = v * 2; log(isdefined(a)); a = 2 * v; log(isdefined(a)); a = v / (1, 0, 1); log(isdefined(a));
	log("types");		a = u + 1; log(isdefined(a)); a = s - 1; log(isdefined(a)); a = v < v; log(isdefined(a)); a = s | 1; log(isdefined(a)); a = ent * 2; log(isdefined(a)); a = list + list; log(isdefined(a)); a = u == 1; log(isdefined(a)); a = s == v; log(isdefined(a)); a = 0.5 + i; a = a % 2; log(isdefined(a)); a = s >= 2; log(isdefined(a)); a = u << 1; log(isdefined(a));
	log("unary");		a = ~s; log(isdefined(a)); a = 0.5 + i; a = ~a; log(isdefined(a)); a = !v; log(isdefined(a)); a = !u; log(isdefined(a)); a = i.size; log(isdefined(a)); a = u.size; log(isdefined(a));
	log("steps");		s++; log(s); u++; log(isdefined(u)); f = 1.5; f--; log(f); ent.label++; log(ent.label); level.none++; log(isdefined(level.none));
	log("index");		a = s[99]; log(isdefined(a)); a = s["x"]; log(isdefined(a)); a = v[3]; log(isdefined(a)); a = v["x"]; log(isdefined(a)); a = i[0]; log(isdefined(a)); a = u[0]; log(isdefined(a)); a = list[v]; log(isdefined(a)); a = list[1.5]; log(isdefined(a)); a = list[90000000]; log(isdefined(a)); a = list[u]; log(isdefined(a));
	log("set index");	s[0] = "T"; log(s); v[0] = 5; log(v); i[0] = 5; log(i); list[v] = 1; log(list.size); list[90000000] = 1; log(list.size); ent.parts[0] = 5; log(ent.parts[0]); s["a"]["b"] = 1; log(s); list[v] = undefined; list[u] = undefined; s[0] = undefined; log(list.size, s);
	log("fields");		a = i.field; log(isdefined(a)); a = u.field; log(isdefined(a)); i.field = 1; log(i); u.field = 1; log(isdefined(u)); u.field = undefined; a = list.field; log(isdefined(a)); a = u.one.two; log(isdefined(a)); u.list[0] = 1; log(isdefined(u)); s.field++; log(s); u.field += 1; log(isdefined(u)); ent.fixed = 1; log(ent.fixed); ent.fixed++; log(ent.fixed); ent.fixed = undefined; log(ent.fixed); level.a.b = 1; log(isdefined(level.a));
	log("conditions");	if (s) log("text is true"); if (u) log("no"); else log("undefined"); if (v) log("no"); while (list) { log("no"); break; } a = u && 1; log(isdefined(a)); a = 0 || v; log(isdefined(a)); a = ent || 1; log(isdefined(a)); for (; s; ) { log("no"); break; }
	log("switch");		switch (v) { case 1: log("no"); break; default: log("default"); break; } switch (u) { case 1: log("no"); } switch (1.5) { default: log("default"); break; } switch (90000000) { case 1: log("no"); break; default: log("default"); break; } switch ("") { case "": log("empty case"); }
	log("vector");		a = (1, s, 3); log(isdefined(a)); a = (u, 1, 1); log(isdefined(a)); a = (1, 1, v); log(isdefined(a));
	log("concat");		long = "0123456789abcdef"; for (n = 0; n < 9; n++) long = long + long; log(long.size); a = long + long; log(isdefined(a)); a = s + ent; log(isdefined(a)); a = u + s; log(isdefined(a)); a = s + list; log(isdefined(a));
	log("builtins");	a = fail(1, "two", ent); log(isdefined(a)); a = failbig(1, 2, 3, 4, 5, 6, 7); log(isdefined(a)); a = ent failmethod(1, "two"); log(isdefined(a)); a = fail(fail(1), fail(2)); log(isdefined(a)); a = getint(); log(isdefined(a)); a = getint("x"); log(isdefined(a)); a = getint(u); log(isdefined(a)); a = getvector(1); log(isdefined(a)); a = getent(i); log(isdefined(a)); a = getent(level); log(isdefined(a)); a = getfloat(s); log(isdefined(a)); a = getfloat(3); log(a); a = getstring(ent); log(isdefined(a)); a = getstring(3); log(a); a = half(1); log(isdefined(a));
	log("still whole", s, i, v, list.size, ent.count);
}

callerrors()
{
	u = undefined; i = 5; f = "text"; ent = entity(17); box = spawnstruct();
	log("call pointers");	a = [[ u ]](1, 2); log(isdefined(a)); a = [[ f ]](); log(isdefined(a)); thread [[ i ]](1, "x"); a = ent [[ u ]](3); log(isdefined(a)); ent thread [[ f ]](1);
	log("call on");		a = u twice(4); log(isdefined(a)); a = i twice(4); log(isdefined(a)); i thread twice(4); a = u [[ ::twice ]](1); log(isdefined(a)); i thread [[ ::twice ]](2); a = box twice(4); log(a); a = i method(1); log(isdefined(a)); a = u method(1, 2, 3, 4, 5, 6, 7); log(isdefined(a)); a = box method(1); log(isdefined(a)); a = level method0(); log(isdefined(a));
	log("too deep");	a = depth(60); log(isdefined(a)); a = deepthread(60); log(isdefined(a)); a = nested(40); log(isdefined(a)); a = 1 + depth(40) + depth(3); log(isdefined(a));
	log("still whole", i, f, depth(20));
}

deepthread(n) { if (n) thread deepthread(n - 1); return n; }

eventerrors()
{
	u = undefined; i = 5; ent = entity(17); v = (1, 1, 1); name = "x";
	log("wait");		wait -1; wait u; wait "x"; wait v; wait 100000000; log("waited on");
	log("notify");		u notify("a"); i notify("a", 1, 2); level notify(i); level notify(u, 1, ent); level notify(v); log("sent");
	log("endon");		u endon("a"); i endon("a"); level endon(i); level endon(u); log("set");
	log("waittill");	thread badwait(0); thread badwait(1); thread badwait(2); thread badwait(3); thread badwait(4); wait 0.05;
	log("still whole", i, v, name);
}

badwait(n)
{
	u = undefined; i = 5;
	if (n == 0) u waittill("a", x);
	if (n == 1) i waittill("a");
	if (n == 2) level waittill(i, x);
	if (n == 3) level waittill(u);
	if (n == 4) level waittillmatch("a", u);
	log("bad wait", n);
}

developer()
{
	log("before");
	prof_begin("work");
	/# log("developer block"); a = 5; log(a); #/
	prof_end("work");
	log("after");
}

endless()
{
	log("endless");
	outer = "kept";
	thread spin();
	log("the caller goes on", outer);
	a = 0;
	for (i = 0; i < 100; i++) a += i;
	log(a);
}

spin() { n = 0; while (true) { n++; } }

load(count)
{
	for (i = 0; i < count; i++) thread player(i);
}

player(id)
{
	self.dummy = 1;
	list = [];
	for (i = 0; i < 16; i++) list[i] = (i, id, i * 0.5);
	for (;;) {
		wait 0.05;
		best = 100000; pick = -1;
		for (i = 0; i < list.size; i++) {
			d = distance(list[i], (id, id, 0));
			if (d < best && isdefined(list[i])) { best = d; pick = i; }
		}
		level.scores[id] = pick; level.total = score(best, pick);
		if (id % 4 == 0) level notify("tick" + id, pick);
	}
}

distance(a, b) { d = a - b; return d[0] * d[0] + d[1] * d[1] + d[2] * d[2]; }
score(a, b) { if (a > b) return a; return b; }
