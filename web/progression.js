// La progression dans un fichier, à garder hors de l'app ou à reprendre sur un autre appareil.
// Un téléphone n'ouvre le partage et ses fichiers que depuis un vrai bouton de la page : deux boutons invisibles suivent ceux que l'app dessine.
if (typeof document !== 'undefined') Module['progression'] = (function () {
  var Lieu = '/sauvegarde/donnees', Jeton = 'lichess_token.txt';  // la connexion à Lichess ne sort jamais de l'appareil
  var boutons = {}, mots = {}, vus = 0;

  function noms() {
    return FS.readdir(Lieu).filter(function (nom) { return nom !== Jeton && nom[0] !== '.' && FS.isFile(FS.stat(Lieu + '/' + nom).mode); });
  }

  function copie() {
    var date = new Date(), deux = function (n) { return String(n).padStart(2, '0'); };
    var jour = date.getFullYear() + '-' + deux(date.getMonth() + 1) + '-' + deux(date.getDate());
    var contenu = { app: 'paws-and-pawns', copie: 1, date: jour, fichiers: {} };
    noms().forEach(function (nom) { contenu.fichiers[nom] = FS.readFile(Lieu + '/' + nom, { encoding: 'utf8' }); });
    return new File([JSON.stringify(contenu)], 'paws-and-pawns-' + jour + '.txt', { type: 'text/plain' });
  }

  function telecharge(fichier) {
    var lien = document.createElement('a');
    lien.href = URL.createObjectURL(fichier);
    lien.download = fichier.name;
    document.body.appendChild(lien);
    lien.click();
    lien.remove();
    setTimeout(function () { URL.revokeObjectURL(lien.href); }, 60000);
  }

  function enregistre() {
    var fichier = copie();
    if (matchMedia('(pointer: coarse)').matches && navigator.canShare && navigator.canShare({ files: [fichier] })) {
      navigator.share({ files: [fichier] }).catch(function (erreur) { if (erreur.name !== 'AbortError') telecharge(fichier); });
    } else {
      telecharge(fichier);
    }
  }

  // Ce qu'une copie contient, ou null si ce fichier n'en est pas une.
  function lis(texte) {
    try {
      var contenu = JSON.parse(texte), liste = Object.keys(contenu.fichiers);
      var sain = contenu.app === 'paws-and-pawns' && contenu.copie === 1 && liste.length > 0 && liste.every(function (nom) {
        return /^[\w-]+\.(txt|ini)$/.test(nom) && nom !== Jeton && typeof contenu.fichiers[nom] === 'string';
      });
      return sain ? contenu.fichiers : null;
    } catch (e) {
      return null;
    }
  }

  function reprends(fichier) {
    fichier.text().then(function (texte) {
      var fichiers = lis(texte);
      if (!fichiers) return alert(mots.refus);
      if (!confirm(mots.remplace)) return;
      MainLoop.pause();  // l'app ne doit plus rien écrire : elle va repartir de la copie
      Module['relu'] = false;
      noms().forEach(function (nom) { FS.unlink(Lieu + '/' + nom); });
      Object.keys(fichiers).forEach(function (nom) { FS.writeFile(Lieu + '/' + nom, fichiers[nom]); });
      FS.syncfs(false, function (erreur) {
        if (erreur) console.error(erreur);
        location.reload();
      });
    }, function () { alert(mots.refus); });
  }

  function cree(nom) {
    var un = document.createElement(nom === 'copie' ? 'button' : 'input');
    if (nom === 'copie') {
      un.type = 'button';
      un.addEventListener('click', enregistre);
    } else {
      un.type = 'file';
      un.addEventListener('change', function () {
        if (un.files.length) reprends(un.files[0]);
        un.value = '';
      });
    }
    un.style.cssText = 'position:fixed;z-index:5;margin:0;padding:0;border:0;opacity:0;cursor:pointer;touch-action:manipulation';
    document.body.appendChild(un);
    return un;
  }

  // La page de l'app n'est plus à l'écran : ses boutons s'effacent avec elle.
  setInterval(function () { if (performance.now() - vus > 250) for (var nom in boutons) boutons[nom].hidden = true; }, 200);

  return {
    // (x, y, w, h) sur une page de large par haut ; appelé à chaque image tant que le bouton se voit.
    pose: function (nom, texte, x, y, w, h, large, haut) {
      var un = boutons[nom] = boutons[nom] || cree(nom), k = Math.min(innerWidth / large, innerHeight / haut);
      un.hidden = false;
      un.setAttribute('aria-label', texte);
      un.style.left = (innerWidth - large * k) / 2 + x * k + 'px';
      un.style.top = (innerHeight - haut * k) / 2 + y * k + 'px';
      un.style.width = w * k + 'px';
      un.style.height = h * k + 'px';
      vus = performance.now();
    },
    dis: function (remplace, refus) { mots = { remplace: remplace, refus: refus }; }
  };
})();
