const $ = selecteur => document.querySelector(selecteur);
const DIFFICULTES = ['', 'Facile', 'Moyen', 'Difficile'];

let etat = null;                                  /* dernière réponse de /api/etat */
let pseudo = sessionStorage.getItem('pseudo') || '';
let defisAdmin = null, mdpAdmin = '';             /* gardés en mémoire seulement : perdus au rechargement */
let detailAffiche = null;                         /* id du défi ouvert */
let vientDetre = null;                            /* id du défi capturé à l'instant : son drapeau se déploie */

/* ---------- Outils ---------- */

function el(nom, attributs = {}, ...enfants) {
  const e = document.createElement(nom);
  for (const [cle, valeur] of Object.entries(attributs)) if (valeur !== false && valeur != null) e.setAttribute(cle, valeur);
  e.append(...enfants);                           /* du texte, jamais du HTML : rien à échapper */
  return e;
}

/* Dessins constants du projet, jamais du texte venu des données : innerHTML est sans danger ici. */
const trait = chemins => `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${chemins}</svg>`;
const DESSINS = {
  __proto__: null,                                /* une catégorie nommée « constructor » n'y trouve rien */
  Web: trait('<circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3c3 3 3.6 6 3.6 9s-.6 6-3.6 9c-3-3-3.6-6-3.6-9S9 6 12 3z"/>'),
  Crypto: trait('<rect x="4.5" y="10.5" width="15" height="10" rx="1.5"/><path d="M8 10.5V7.5a4 4 0 0 1 8 0v3M12 14.5v2.5"/>'),
  Reverse: trait('<path d="M8 6l-5 6 5 6M16 6l5 6-5 6M13.5 4l-3 16"/>'),
  autre: trait('<circle cx="10.5" cy="10.5" r="6.5"/><path d="M15.5 15.5L21 21"/>'),
  drapeau: trait('<path d="M5 21.5V3"/><path class="toile" fill="currentColor" d="M6 3.8h13l-3.2 4.4 3.2 4.4H6z"/>'),
};

function dessin(nom) {
  const modele = el('template');
  modele.innerHTML = DESSINS[nom] || DESSINS.autre;
  return modele.content.firstChild;
}

/* Chaque catégorie a sa couleur ; celles que l'administrateur ajoute prennent les suivantes. */
function teinte(categorie) {
  const fixes = ['Web', 'Crypto', 'Reverse'];
  const ajoutees = [...new Set(etat.defis.map(d => d.categorie))].filter(c => !fixes.includes(c)).sort();
  return `--c:var(--cat-${[...fixes, ...ajoutees].indexOf(categorie) % 7})`;
}

const infos = defi => `${defi.categorie}, ${DIFFICULTES[defi.difficulte].toLowerCase()}`;
const unite = n => n > 1 ? 'points' : 'point';

const pluriel = (n, mot) => `${n} ${mot}${n > 1 ? 's' : ''}`;

async function api(route, donnees) {
  const options = donnees && { method: 'POST', headers: { 'X-CyberQuest': '1' }, body: new URLSearchParams(donnees) };
  let reponse;
  try {
    reponse = await fetch('/api/' + route, options);
  } catch {
    throw new Error('Serveur injoignable. Relancez cyberquest_web depuis le dossier du projet, puis rechargez la page.');
  }
  const json = await reponse.json();
  if (!reponse.ok) throw new Error(json.erreur);
  return json;
}

/* Envoie un formulaire : boutons bloqués pendant l'envoi, erreur affichée dans son .message. */
async function envoyer(formulaire, action) {
  const message = formulaire.querySelector('.message'), boutons = formulaire.querySelectorAll('button');
  message.textContent = '';
  message.classList.remove('erreur');
  boutons.forEach(b => b.disabled = true);
  try {
    await action(message);
  } catch (err) {
    message.textContent = err.message;
    message.classList.add('erreur');
    message.scrollIntoView({ block: 'nearest' });
  } finally {
    boutons.forEach(b => b.disabled = false);
  }
}

/* ---------- État et navigation ---------- */

async function actualiser() {
  const avant = etat?.defis.find(d => d.id === detailAffiche);
  try {
    const nouveau = await api('etat?' + new URLSearchParams({ pseudo }));
    $('#panne').hidden = true;
    if (JSON.stringify(nouveau) === JSON.stringify(etat)) return;   /* redessiner pendant un clic le ferait perdre */
    etat = nouveau;
  } catch (err) {
    $('#panne').textContent = err.message;
    $('#panne').hidden = false;
    return;
  }
  afficherJoueur();
  afficherListe();
  afficherClassement();
  const ouvert = etat.defis.find(d => d.id === detailAffiche);
  if (avant && ouvert && ouvert.resolu !== avant.resolu) afficherDetail(ouvert);   /* capturé ici ou dans le terminal */
}

function afficherJoueur() {
  const j = etat.joueur;
  $('#connexion').hidden = !!j;
  $('#joueur').hidden = !j;
  if (!j) return;
  $('#nom-joueur').textContent = $('#nom-joueur').title = j.pseudo;
  $('#score').textContent = j.score;
  $('#unite').textContent = unite(j.score);
}

function naviguer() {
  if (!etat) return;
  const [vue, id] = (location.hash.slice(1) || 'defis').split('-');
  const active = ['classement', 'admin'].includes(vue) ? vue : 'defis';
  for (const nom of ['defis', 'classement', 'admin']) {
    $('#vue-' + nom).hidden = nom !== active;
    const lien = $(`nav a[href="#${nom}"]`);
    if (nom === active) lien.setAttribute('aria-current', 'page'); else lien.removeAttribute('aria-current');
  }
  if (active === 'admin') afficherAcces();
  else fermerAdmin();
  if (active !== 'defis' && $('.vient')) detailAffiche = null;   /* sinon l'animation reprend au retour */
  if (active === 'defis') {
    const defi = vue === 'defi' && etat.defis.find(d => d.id === Number(id));
    ouvrirDefi(defi || null);
  }
}

/* ---------- Liste des défis ---------- */

function afficherListe() {
  const filtres = $('#filtres').elements;
  const choisie = filtres.categorie.value;
  const categories = [...new Set(etat.defis.map(d => d.categorie))].sort();
  filtres.categorie.replaceChildren(el('option', { value: '' }, 'Catégories'), ...categories.map(c => el('option', {}, c)));
  filtres.categorie.value = categories.includes(choisie) ? choisie : '';
  $('#categories').replaceChildren(...categories.map(c => el('option', { value: c })));

  const texte = filtres.texte.value.trim().toLowerCase();
  const visibles = etat.defis.filter(d =>
    (!texte || d.titre.toLowerCase().includes(texte) || String(d.id) === texte) &&
    (!filtres.categorie.value || d.categorie === filtres.categorie.value) &&
    (!filtres.difficulte.value || d.difficulte === Number(filtres.difficulte.value)));

  const n = etat.defis.length, reste = etat.defis.filter(d => !d.resolu).length;
  const fini = n > 0 && reste === 0;
  $('#titre-accueil').textContent = fini ? 'Bravo, tous les flags sont capturés' : `${reste < n ? 'Encore ' : ''}${pluriel(reste, 'flag')} à trouver`;
  $('#consigne').textContent = fini ? 'Il ne reste aucun défi à résoudre.' : 'Chaque défi cache un flag, un texte de la forme CTF{...}.';

  $('#liste-vide').hidden = visibles.length > 0;
  $('#liste').replaceChildren(...visibles.map(d => el('li', {},
    el('a', { href: '#defi-' + d.id, class: 'tuile' + (d.resolu ? ' capturee' : ''), style: teinte(d.categorie) },
      dessin(d.categorie),
      el('span', { class: 'titre' }, d.titre),
      el('span', { class: 'infos' }, infos(d)),
      d.resolu ? el('span', { class: 'points' }, dessin('drapeau'), 'Capturé')
        : el('span', { class: 'points' }, d.points + ' ', el('small', {}, unite(d.points)))))));
}

/* ---------- Un défi ---------- */

function ouvrirDefi(defi) {
  const ancien = detailAffiche, change = ancien !== (defi && defi.id);
  const quitte = !defi && $('#detail').contains(document.activeElement);
  detailAffiche = defi && defi.id;
  vientDetre = null;
  $('#accueil').hidden = !!defi;
  $('#detail').hidden = !defi;
  if (quitte) $(`#liste a[href="#defi-${ancien}"]`)?.focus();
  if (change && defi) {
    afficherDetail(defi);
    scrollTo(0, 0);
    $('#detail').focus({ preventScroll: true });
  }
}

function afficherDetail(defi) {
  const corps = el('div', { class: 'corps' }, fichierJoint(defi));
  if (!defi.resolu) corps.append(etat.joueur ? zoneDeJeu(defi) : invitation());
  $('#detail').setAttribute('aria-label', defi.id === vientDetre ? `Flag capturé, +${pluriel(defi.points, 'point')}` : defi.titre);
  $('#detail').replaceChildren(el('div', { class: 'defi', style: teinte(defi.categorie) },
    el('div', { class: 'bandeau' }, dessin(defi.categorie),
      el('div', {}, el('h2', {}, defi.titre), el('p', {}, `${infos(defi)}, ${pluriel(defi.points, 'point')}`)),
      el('a', { class: 'bouton', href: '#defis' }, 'Tous les défis')),
    defi.resolu ? zoneCapturee(defi) : '',
    corps));
}

function invitation() {
  const bouton = el('button', { type: 'button' }, 'Entrer mon pseudo');
  bouton.addEventListener('click', () => $('#pseudo').focus());
  return el('div', { class: 'aide' },
    el('p', { class: 'invite' }, 'Connectez-vous pour demander des indices et soumettre un flag.'), bouton);
}

function zoneCapturee(defi) {
  const vient = defi.id === vientDetre;
  return el('div', { class: 'capture' + (vient ? ' vient' : ''), role: 'status' }, dessin('drapeau'),
    el('p', {}, el('strong', {}, ...(vient ? [`+${defi.points} `, el('small', {}, unite(defi.points))] : ['Flag capturé'])),
      vient ? `Flag capturé ! Score total : ${etat.joueur.score}.` : `Ce défi est résolu, il vous a rapporté ${pluriel(defi.points, 'point')}.`));
}

function fichierJoint(defi) {
  const bloc = el('div', { class: 'fichier' });
  if (!defi.fichier) return bloc;
  const url = '/' + defi.fichier.split('/').map(encodeURIComponent).join('/');
  bloc.append(el('h3', {}, 'Fichier joint'));
  if (defi.fichier.endsWith('.txt')) {
    const pre = el('pre', { tabindex: '0' }, 'Chargement…');
    bloc.append(pre);
    fetch(url).then(async r => pre.textContent = r.ok ? (await r.text()).trim() : `Fichier introuvable : ${defi.fichier}`,
      () => pre.textContent = `Fichier illisible : ${defi.fichier}`);
  } else if (defi.fichier.endsWith('.html')) {
    bloc.append(el('p', {}, el('a', { href: url, target: '_blank', rel: 'noopener' }, 'Ouvrir la page du défi'), ' (nouvel onglet)'));
  } else {
    bloc.append(el('p', {}, el('a', { href: url, download: '' }, 'Télécharger ' + defi.fichier.split('/').pop()),
      ' et l\'analyser avec un outil externe.'));
  }
  return bloc;
}

function zoneDeJeu(defi) {
  const indices = el('ul', { class: 'indices' });
  const bouton = el('button', { type: 'button', class: 'discret' });
  const compter = () => {
    const reste = defi.indices - indices.children.length;
    bouton.textContent = reste > 0 ? `Demander un indice (${pluriel(reste, 'restant')})`
      : defi.indices ? 'Plus d\'indices disponibles' : 'Pas d\'indice pour ce défi';
    bouton.disabled = reste <= 0;
  };
  compter();

  const formulaire = el('form', { class: 'soumission' },
    el('label', { for: 'flag' }, 'Flag'),
    el('input', { id: 'flag', class: 'code', maxlength: '79', placeholder: 'CTF{...}', autocomplete: 'off', spellcheck: 'false', required: '' }),
    el('button', {}, 'Soumettre le flag'),
    el('p', { class: 'message', role: 'status' }));

  bouton.addEventListener('click', async () => {
    bouton.disabled = true;
    try {
      const { texte } = await api('indice?' + new URLSearchParams({ id: defi.id, n: indices.children.length }));
      indices.append(el('li', {}, el('strong', {}, `Indice ${indices.children.length + 1} : `), texte));
    } catch (err) {
      const message = formulaire.querySelector('.message');
      message.textContent = err.message;
      message.classList.add('erreur');
    }
    compter();
  });

  formulaire.addEventListener('submit', ev => {
    ev.preventDefault();
    envoyer(formulaire, async () => {
      const { resultat } = await api('flag', { pseudo, id: defi.id, flag: $('#flag').value });
      if (resultat === 'faux') { $('#flag').select(); throw new Error('Mauvais flag, réessayez.'); }
      const avant = etat.joueur.score;
      if (resultat === 'ok') vientDetre = defi.id;
      await actualiser();
      if (detailAffiche !== defi.id) return;
      vientDetre = null;                          /* l'animation ne se joue qu'une fois */
      $('#detail').focus({ preventScroll: true });
      scrollTo(0, 0);
      $('#score').textContent = avant;            /* le score monte quand la couleur a envahi le panneau */
      setTimeout(() => $('#score').textContent = etat.joueur?.score, 370);
    });
  });

  return el('div', { class: 'jeu' }, el('div', { class: 'aide', 'aria-live': 'polite' }, indices, bouton), formulaire);
}

/* ---------- Classement ---------- */

function afficherClassement() {
  $('#classement-vide').hidden = etat.classement.length > 0;
  $('#vue-classement table').hidden = etat.classement.length === 0;
  const total = etat.defis.length;
  $('#rangs').replaceChildren(...etat.classement.map((j, i) => {
    const suite = el('span', { class: 'suite', 'aria-hidden': 'true' });
    if (total <= 12) for (let k = 0; k < total; k++) suite.append(el('i', { class: k < j.resolus ? 'plein' : '' }));
    const moi = j.pseudo === etat.joueur?.pseudo;
    return el('tr', { class: moi ? 'moi' : null },
      el('td', {}, String(i + 1)), el('td', {}, j.pseudo, moi ? ' (vous)' : ''),
      el('td', {}, suite, String(j.resolus)), el('td', { class: 'nombre' }, String(j.score)));
  }));
}

/* ---------- Administration ---------- */

function afficherAcces() {
  $('#acces').hidden = !!defisAdmin;
  $('#edition').hidden = !defisAdmin;
  $('#aide-acces').textContent = etat.admin
    ? 'Entrez le mot de passe administrateur pour ajouter ou modifier des défis.'
    : 'Première utilisation : choisissez le mot de passe administrateur (8 caractères minimum). Il servira aussi dans le terminal.';
  $('#champ-confirmation').hidden = etat.admin;
  $('#acces').elements.confirmation.required = !etat.admin;
  $('#acces button').textContent = etat.admin ? 'Ouvrir l\'administration' : 'Créer le mot de passe';
}

/* Comme dans le terminal, le mot de passe est redemandé à chaque entrée et à chaque changement de joueur : le joueur suivant ne voit pas les flags. */
function fermerAdmin() {
  defisAdmin = null;
  mdpAdmin = '';
  $('#edition').reset();
  $('#edition .message').textContent = '';
}

function remplirEdition(id) {
  const champs = $('#edition').elements;
  const defi = defisAdmin.find(d => d.id === Number(id));
  champs.choix.replaceChildren(el('option', { value: '' }, 'Nouveau défi'),
    ...defisAdmin.map(d => el('option', { value: d.id }, `${d.id}. ${d.titre}`)));
  champs.choix.value = defi ? defi.id : '';
  champs.id.value = defi ? defi.id : Math.max(0, ...defisAdmin.map(d => d.id)) + 1;
  champs.id.readOnly = !!defi;
  for (const nom of ['titre', 'categorie', 'flag', 'fichier']) champs[nom].value = defi ? defi[nom] : '';
  champs.difficulte.value = defi ? defi.difficulte : 1;
  champs.points.value = defi ? defi.points : 10;
  champs.indices.value = defi ? defi.indices.join('\n') : '';
}

$('#acces').addEventListener('submit', ev => {
  ev.preventDefault();
  const champs = ev.target.elements;
  envoyer(ev.target, async () => {
    const mdp = champs.mdp.value;
    try {
      ({ defis: defisAdmin } = await api('admin', { mdp, confirmation: champs.confirmation.value }));
    } finally {
      await actualiser();
      afficherAcces();
    }
    mdpAdmin = mdp;
    ev.target.reset();
    remplirEdition(defisAdmin[0]?.id);
    $('#edition').elements.choix.focus();
  });
});

$('#edition').elements.choix.addEventListener('change', ev => {
  $('#edition .message').textContent = '';
  remplirEdition(ev.target.value);
});

$('#edition').addEventListener('submit', ev => {
  ev.preventDefault();
  const c = ev.target.elements;
  envoyer(ev.target, async message => {
    const donnees = { mdp: mdpAdmin };
    for (const nom of ['id', 'titre', 'categorie', 'difficulte', 'points', 'flag', 'fichier']) donnees[nom] = c[nom].value.trim();
    if (!c.choix.value) donnees.nouveau = 1;
    c.indices.value.split('\n').map(t => t.trim()).filter(Boolean).forEach((texte, k) => donnees['indice' + k] = texte);
    ({ defis: defisAdmin } = await api('defi', donnees));
    remplirEdition(donnees.id);
    detailAffiche = null;                         /* le défi ouvert a pu changer */
    await actualiser();
    message.textContent = donnees.nouveau ? 'Défi ajouté.' : 'Défi enregistré.';
  });
});

/* ---------- Joueur ---------- */

async function changerJoueur(nom) {
  pseudo = nom;
  sessionStorage.setItem('pseudo', nom);
  detailAffiche = null;
  fermerAdmin();
  await actualiser();
  naviguer();
  if (!detailAffiche) $(etat.joueur ? 'nav a[aria-current]' : '#pseudo').focus();   /* le formulaire utilisé vient de disparaître */
}

$('#connexion').addEventListener('submit', ev => {
  ev.preventDefault();
  const nom = $('#pseudo').value.trim(), inscription = ev.submitter?.value === 'inscription';
  envoyer(ev.target, async () => {
    if (inscription) await api('inscription', { pseudo: nom });
    else if (!(await api('etat?' + new URLSearchParams({ pseudo: nom }))).joueur) throw new Error('Joueur inconnu. Vérifiez le pseudo ou inscrivez-vous.');
    await changerJoueur(nom);
    ev.target.reset();
  });
});

$('#deconnexion').addEventListener('click', () => changerJoueur(''));

/* ---------- Démarrage ---------- */

$('#filtres').addEventListener('input', afficherListe);
$('#filtres').addEventListener('submit', ev => ev.preventDefault());
addEventListener('hashchange', naviguer);
addEventListener('focus', () => etat && actualiser());      /* le terminal a pu changer les scores */
actualiser().then(naviguer);
