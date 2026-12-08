# Live simulation stream

A web page with a start button. The first press launches the game in an endless simulation and streams its
video and audio with Unreal's Pixel Streaming. Everyone on the page watches the same instance. Viewers
cannot control it. It stops 60 seconds after the last visible page goes away.

Needs Windows with an NVIDIA or AMD graphics card, Node 22 or later, and:

1. The game packaged with the **PixelStreaming2** plugin enabled, in
   `%LOCALAPPDATA%\KestrelStream\game` (or point `GAME_EXE` at the Shipping exe).
2. Epic's [PixelStreamingInfrastructure](https://github.com/EpicGamesExt/PixelStreamingInfrastructure)
   branch `UE5.8` in `%LOCALAPPDATA%\KestrelStream\infra`, built with `npm ci` and
   `npm run build:all:cjs` (or point `SIGNALLING` at its `SignallingWebServer` folder).

```
node Stream/server.js        # http://127.0.0.1:8090
node --test Stream/server.test.js
```

The service listens on this computer only. To publish it, point a tunnel or reverse proxy at port 8090.

Video travels over WebRTC straight from this computer to each viewer, which a tunnel cannot carry. `peer.json`
names a free public STUN server for that. No relay is used, so nothing here can run up a bill. The limits:
viewers can see this computer's public IP address, and some strict networks (offices, some mobile carriers)
will show no picture. Epic's server also listens on port 8091 on all network adapters, so leave that port
closed in the firewall.
