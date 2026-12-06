const CACHE = 'jls-shell-v1:' + self.registration.scope;
const ASSETS = ['./', './index.html', './manifest.webmanifest', './pwa-icon.svg', './pwa-register.js', './loader.js', './example.wasm'];
self.addEventListener('install', event => {
    event.waitUntil(caches.open(CACHE).then(cache => cache.addAll(ASSETS)));
});
self.addEventListener('fetch', event => {
    if (event.request.method !== 'GET') return;
    const url = new URL(event.request.url);
    if (!ASSETS.some(asset => new URL(asset, self.registration.scope).href === url.href)) return;
    event.respondWith(fetch(event.request).catch(() => caches.open(CACHE).then(cache => cache.match(event.request))));
});
