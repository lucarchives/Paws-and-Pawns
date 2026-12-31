// Les réglages, les parties et la progression sont gardés par le navigateur.
// Tant qu'ils n'ont pas été relus en entier, rien n'y est écrit : une lecture ratée ou coupée ne doit jamais les effacer.
Module['preRun'] = Module['preRun'] || [];
Module['preRun'].push(function () {
  var ecris = IDBFS.queuePersist;
  Module['relu'] = false;
  IDBFS.queuePersist = function (mount) { if (Module['relu']) ecris(mount); };
  FS.mkdir('/sauvegarde');
  FS.mount(IDBFS, { autoPersist: true }, '/sauvegarde');
  addRunDependency('sauvegarde');
  (function lis(essai) {
    var suivi = false, attente = setTimeout(suite, 8000, new Error('sans réponse'));
    function suite(erreur) {
      if (suivi) return;
      suivi = true;
      clearTimeout(attente);
      if (erreur) console.error('Progression, lecture', essai, erreur);
      if (erreur && essai < 5) {
        try { IDBFS.quit(); } catch (e) {}  // la connexion est à refaire
        return setTimeout(lis, 250 * essai, essai + 1);
      }
      Module['relu'] = !erreur;
      if (erreur) alert(/^fr/i.test(navigator.language || '')
        ? 'Votre progression n\'a pas pu être relue. Elle n\'est pas effacée : fermez l\'app, puis rouvrez-la. En attendant, rien ne sera enregistré.'
        : 'Your progress could not be read. It is not lost: close the app, then open it again. Until then, nothing will be saved.');
      removeRunDependency('sauvegarde');
    }
    FS.syncfs(true, suite);
  })(1);
});
