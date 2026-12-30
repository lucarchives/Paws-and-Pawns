// Un hébergement simple (GitHub Pages) n'envoie pas les deux en-têtes qu'exigent les calculs en parallèle : on les ajoute ici.
// Au passage, l'application reste jouable sans connexion.
const Cache = 'paws-and-pawns';
self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', event => event.waitUntil(self.clients.claim()));

function isolated(answer) {
  if (!answer || answer.status === 0) return answer;
  const headers = new Headers(answer.headers);
  headers.set('Cross-Origin-Opener-Policy', 'same-origin');
  headers.set('Cross-Origin-Embedder-Policy', 'require-corp');
  headers.set('Cross-Origin-Resource-Policy', 'same-origin');
  return new Response(answer.body, {status: answer.status, statusText: answer.statusText, headers});
}

async function keep(request, answer) {
  const cache = await caches.open(Cache), url = new URL(request.url);
  // D'une version à l'autre, le même fichier change de « ?v= » : l'ancien ne sert plus.
  for (const old of await cache.keys()) if (new URL(old.url).pathname === url.pathname && old.url !== request.url) await cache.delete(old);
  await cache.put(request, answer);
}

self.addEventListener('fetch', event => {
  const request = event.request, url = new URL(request.url);
  if (request.method !== 'GET' || url.origin !== self.location.origin || request.headers.has('range')) return;
  event.respondWith((async () => {
    const versioned = url.searchParams.has('v');
    const kept = versioned && await caches.match(request);
    if (kept) return isolated(kept);
    try {
      const answer = await fetch(request);
      if (answer.ok) event.waitUntil(keep(request, answer.clone()).catch(() => {}));
      return isolated(answer);
    } catch (error) {
      const old = await caches.match(request, {ignoreSearch: !versioned});
      if (old) return isolated(old);
      throw error;
    }
  })());
});
