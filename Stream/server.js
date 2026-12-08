// Starts one shared, streamed simulation when a visitor asks, and stops it when nobody is looking.
//   node Stream/server.js            then open http://127.0.0.1:8090
// GAME_EXE    the packaged game built with Pixel Streaming (UAVTrainer-Win64-Shipping.exe)
// SIGNALLING  the SignallingWebServer folder of Epic's PixelStreamingInfrastructure, already built
// peer.json names the free STUN server that lets a viewer connect straight to this computer.
'use strict';
const http = require('http');
const net = require('net');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const SEEN_MS = 15000; // a page counts as watching this long after its last heartbeat
const IDLE_MS = 60000; // stop after this long with nobody watching
const BOOT_MS = 180000; // give up on a start that never produces a stream
const PLAYER_PORT = 8091;
const STREAMER_PORT = 8888;
const HOME = path.join(process.env.LOCALAPPDATA || '.', 'KestrelStream');

/** The on/off rules, separate from processes and HTTP so they can be tested. */
function createSession({ launch, now = Date.now }) {
	const viewers = new Map(); // id -> time of last heartbeat
	let running = null, live = false, since = 0, lastSeen = 0;

	const stop = () => {
		if (!running) return;
		const handle = running;
		running = null;
		live = false;
		handle.stop();
	};
	return {
		stop,
		beat(id) {
			lastSeen = now();
			if (viewers.size < 1000 || viewers.has(id)) viewers.set(id, lastSeen);
		},
		start() {
			if (running) return;
			since = lastSeen = now();
			const handle = launch(() => { if (running === handle) stop(); });
			running = handle;
		},
		async tick() {
			for (const [id, at] of viewers) if (now() - at > SEEN_MS) viewers.delete(id);
			if (!running) return;
			if (now() - lastSeen > IDLE_MS) return stop();
			if (live) return;
			const handle = running;
			const ready = await handle.ready();
			if (running !== handle) return;
			if (ready) live = true;
			else if (now() - since > BOOT_MS) stop();
		},
		status: () => ({ state: !running ? 'off' : live ? 'live' : 'starting', viewers: viewers.size }),
	};
}

function launchStream(onExit) {
	const signalling = process.env.SIGNALLING || path.join(HOME, 'infra', 'SignallingWebServer');
	const game = process.env.GAME_EXE || path.join(HOME, 'game', 'UAVTrainer', 'Binaries', 'Win64', 'UAVTrainer-Win64-Shipping.exe');

	const args = ['dist/index.js', '--no_config', '--serve', '--rest_api', '--max_players', '8',
		'--player_port', String(PLAYER_PORT), '--streamer_port', String(STREAMER_PORT), '--streamer_host', '127.0.0.1',
		'--http_root', path.join(signalling, 'www'), '--log_folder', path.join(signalling, 'logs')];
	args.push('--peer_options_file', path.join(__dirname, 'peer.json'));

	// shortcut: if this service is force-killed, both children keep running; run it as a supervised task if that happens.
	const children = [
		spawn(process.execPath, args, { cwd: signalling, stdio: 'ignore' }),
		spawn(game, ['UAVTrainer', '-UAVStream', '-RenderOffScreen', '-AudioMixer', '-ResX=1280', '-ResY=720', '-ForceRes',
			'-Unattended', `-PixelStreamingConnectionURL=ws://127.0.0.1:${STREAMER_PORT}`,
			// Every viewer costs this much home upload.
			'-PixelStreamingWebRTCMaxBitrate=6000000'], { stdio: 'ignore' }),
	];
	for (const child of children) {
		child.on('error', (error) => { console.error(error.message); onExit(); });
		child.on('exit', onExit);
	}
	console.log('stream starting');
	return {
		stop() {
			console.log('stream stopping');
			for (const child of children) child.kill();
		},
		async ready() {
			try {
				const answer = await fetch(`http://127.0.0.1:${PLAYER_PORT}/api/streamers`, { signal: AbortSignal.timeout(2000) });
				return answer.ok && (await answer.json()).length > 0;
			} catch {
				return false;
			}
		},
	};
}

function createServer(session, playerPort = PLAYER_PORT) {
	const page = fs.readFileSync(path.join(__dirname, 'index.html'));
	// The signalling server's REST API is for this service only.
	const forwardable = (url) => session.status().state === 'live' && !url.toLowerCase().includes('/api');

	const server = http.createServer((req, res) => {
		const url = new URL(req.url, 'http://local');
		if (url.pathname === '/') {
			res.writeHead(200, { 'content-type': 'text/html; charset=utf-8', 'cache-control': 'no-cache' });
			return res.end(page);
		}
		if (url.pathname === '/control/status' || (url.pathname === '/control/start' && req.method === 'POST')) {
			const id = (url.searchParams.get('id') || '').slice(0, 40);
			if (id) session.beat(id);
			if (url.pathname === '/control/start') session.start();
			res.writeHead(200, { 'content-type': 'application/json', 'cache-control': 'no-store' });
			return res.end(JSON.stringify(session.status()));
		}
		if (!forwardable(req.url)) {
			res.writeHead(404);
			return res.end();
		}
		const onward = http.request({ host: '127.0.0.1', port: playerPort, path: req.url, method: req.method, headers: req.headers }, (answer) => {
			res.writeHead(answer.statusCode, answer.headers);
			answer.pipe(res);
		});
		onward.on('error', () => res.destroy());
		req.pipe(onward);
	});

	// The player's signalling websocket, passed through byte for byte.
	server.on('upgrade', (req, socket, head) => {
		socket.on('error', () => socket.destroy());
		if (!forwardable(req.url)) return socket.destroy();
		const onward = net.connect(playerPort, '127.0.0.1', () => {
			let headers = '';
			for (let i = 0; i < req.rawHeaders.length; i += 2) headers += `${req.rawHeaders[i]}: ${req.rawHeaders[i + 1]}\r\n`;
			onward.write(`${req.method} ${req.url} HTTP/1.1\r\n${headers}\r\n`);
			onward.write(head);
			socket.pipe(onward).pipe(socket);
		});
		onward.on('error', () => socket.destroy());
		socket.on('close', () => onward.destroy());
	});
	return server;
}

module.exports = { createSession, createServer, SEEN_MS, IDLE_MS, BOOT_MS };

if (require.main === module) {
	const session = createSession({ launch: launchStream });
	setInterval(() => session.tick(), 2000);
	for (const signal of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(signal, () => { session.stop(); process.exit(0); });
	createServer(session).listen(Number(process.env.PORT) || 8090, '127.0.0.1', () => console.log('listening on http://127.0.0.1:8090'));
}
