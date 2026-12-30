// SPDX-License-Identifier: GPL-3.0-only
// GitHub Pages does not offer site-configurable response headers. Supply
// cross-origin isolation to the same-origin Qt/WASM application via navigation.
self.addEventListener("install", () => self.skipWaiting());
self.addEventListener("activate", event => event.waitUntil(self.clients.claim()));
self.addEventListener("fetch", event => {
    const request = event.request;
    if (request.method !== "GET" || new URL(request.url).origin !== self.location.origin) return;
    event.respondWith((async () => {
        const response = await fetch(request);
        if (response.type !== "opaque" && response.status !== 0) {
            const headers = new Headers(response.headers);
            headers.set("Cross-Origin-Opener-Policy", "same-origin");
            headers.set("Cross-Origin-Embedder-Policy", "require-corp");
            headers.set("Cross-Origin-Resource-Policy", "same-origin");
            return new Response(response.body,{status:response.status,statusText:response.statusText,headers});
        }
        return response;
    })());
});
