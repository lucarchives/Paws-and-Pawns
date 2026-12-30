// Les réglages, les parties et la progression sont gardés par le navigateur.
Module['preRun'] = Module['preRun'] || [];
Module['preRun'].push(function () {
  FS.mkdir('/sauvegarde');
  FS.mount(IDBFS, { autoPersist: true }, '/sauvegarde');
  addRunDependency('sauvegarde');
  FS.syncfs(true, function (erreur) { if (erreur) console.error(erreur); removeRunDependency('sauvegarde'); });
});
