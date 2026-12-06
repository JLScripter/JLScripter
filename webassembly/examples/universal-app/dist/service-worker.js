const PREFIX = 'jls-shell-v2:' + self.registration.scope + ':';
const CACHE = PREFIX + 'e24ffd677a231803';
const ASSETS = ['./', './index.html', './manifest.webmanifest', './pwa-icon.svg', './pwa-icon-192.png', './pwa-icon-512.png', './pwa-register.js', './loader.js', './example.wasm', './assets/style.css', './manifest.json'];
self.addEventListener('install', event => {
    event.waitUntil(caches.open(CACHE).then(cache => cache.addAll(ASSETS.map(path => new Request(path, {cache: 'reload'})))));
});
self.addEventListener('activate', event => {
    event.waitUntil(caches.keys().then(keys => Promise.all(keys.filter(key => key.startsWith(PREFIX) && key !== CACHE).map(key => caches.delete(key)))));
});
self.addEventListener('fetch', event => {
    if (event.request.method !== 'GET') return;
    const url = new URL(event.request.url);
    if (!ASSETS.some(asset => new URL(asset, self.registration.scope).href === url.href)) return;
    event.respondWith(caches.open(CACHE).then(async cache => (await cache.match(event.request)) || fetch(event.request)));
});
