// node --test Stream/
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const http = require('node:http');
const { createSession, createServer, IDLE_MS, BOOT_MS } = require('./server');

function fake() {
	const world = { time: 0, launches: 0, stops: 0, ready: false, crash: null };
	world.session = createSession({
		now: () => world.time,
		launch: (onExit) => {
			++world.launches;
			world.crash = onExit;
			return { stop: () => ++world.stops, ready: async () => world.ready };
		},
	});
	return world;
}

test('nothing runs until someone presses start, and everyone shares one instance', async () => {
	const w = fake();
	w.session.beat('a');
	await w.session.tick();
	assert.strictEqual(w.launches, 0);
	w.session.start();
	w.session.beat('b');
	w.session.start();
	assert.strictEqual(w.launches, 1);
	w.ready = true;
	await w.session.tick();
	assert.deepStrictEqual(w.session.status(), { state: 'live', viewers: 2 });
});

test('stops once nobody is looking', async () => {
	const w = fake();
	w.session.beat('a');
	w.session.start();
	w.ready = true;
	for (; w.time < IDLE_MS * 3; w.time += 5000) {
		w.session.beat('a');
		await w.session.tick();
	}
	assert.strictEqual(w.stops, 0);
	w.time += IDLE_MS + 1;
	await w.session.tick();
	assert.strictEqual(w.stops, 1);
	assert.deepStrictEqual(w.session.status(), { state: 'off', viewers: 0 });
});

test('a crash or a start that never connects turns it off', async () => {
	const w = fake();
	w.session.start();
	w.crash();
	assert.strictEqual(w.session.status().state, 'off');
	w.session.start();
	for (; w.time <= BOOT_MS + 5000; w.time += 5000) {
		w.session.beat('a');
		await w.session.tick();
	}
	assert.strictEqual(w.session.status().state, 'off');
});

test('only a live stream is forwarded, and never its REST API', async (t) => {
	const w = fake();
	const behind = http.createServer((req, res) => res.end('player'));
	await new Promise((done) => behind.listen(0, '127.0.0.1', done));
	const front = createServer(w.session, behind.address().port);
	await new Promise((done) => front.listen(0, '127.0.0.1', done));
	t.after(() => { front.close(); behind.close(); });
	const get = (path, options) => fetch(`http://127.0.0.1:${front.address().port}${path}`, options);

	assert.strictEqual((await get('/player.html')).status, 404);
	assert.strictEqual((await (await get('/control/start?id=a', { method: 'POST' })).json()).state, 'starting');
	w.ready = true;
	await w.session.tick();
	assert.strictEqual(await (await get('/player.html')).text(), 'player');
	assert.strictEqual((await get('/api/streamers')).status, 404);
	assert.strictEqual((await get('/API/streamers')).status, 404);
});

test('the signalling websocket handshake reaches the server unchanged', async (t) => {
	const w = fake();
	const behind = http.createServer();
	behind.on('upgrade', (req, socket) => socket.end(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nX-Key: ${req.headers['sec-websocket-key']}\r\n\r\n`));
	await new Promise((done) => behind.listen(0, '127.0.0.1', done));
	const front = createServer(w.session, behind.address().port);
	await new Promise((done) => front.listen(0, '127.0.0.1', done));
	t.after(() => { front.close(); behind.close(); });
	w.session.start();
	w.ready = true;
	await w.session.tick();

	const key = await new Promise((done, fail) => {
		const ask = http.request({ port: front.address().port, headers: { connection: 'Upgrade', upgrade: 'websocket', 'sec-websocket-key': 'abc123', 'sec-websocket-version': '13' } });
		ask.on('upgrade', (answer, socket) => { socket.destroy(); done(answer.headers['x-key']); });
		ask.on('response', (answer) => fail(new Error(`HTTP ${answer.statusCode}`)));
		ask.on('error', fail);
		ask.end();
	});
	assert.strictEqual(key, 'abc123');
});
