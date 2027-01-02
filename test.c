/* Tests : make test   (web.c, qui inclut main.c, est inclus pour accéder aux fonctions static) */
#define SANS_MAIN_WEB
#define FICHIER_ADMIN "test_admin.dat"      /* ne pas toucher aux vraies données */
#define FICHIER_DEFIS "test_defis.dat"
#define FICHIER_JOUEURS "test_joueurs.dat"
#include "web.c"
#include <assert.h>

static void lireFichier(const char *chemin, char *buf, size_t taille)
{
    FILE *f = fopen(chemin, "rb");
    assert(f != NULL);
    buf[fread(buf, 1, taille - 1, f)] = '\0';
    fclose(f);
}

static void ecrireFichier(const char *chemin, const char *texte)
{
    FILE *f = fopen(chemin, "w");
    assert(f != NULL);
    fputs(texte, f);
    fclose(f);
}

/* Simule une saisie au clavier. */
static void saisir(const char *texte)
{
    ecrireFichier("test_saisie.txt", texte);
    FILE *f = freopen("test_saisie.txt", "r", stdin);
    assert(f != NULL);
}

static void testFichiersDesDefis(void)
{
    Plateforme p;
    initPlateforme(&p);
    chargerDefisParDefaut(&p);
    for (int i = 0; i < p.nbDefis; i++) {
        FILE *f = fopen(p.listeDefis[i].fichier, "rb");
        if (!f) fprintf(stderr, "Défi %d : fichier joint absent\n", p.listeDefis[i].id);
        assert(f != NULL);
        fclose(f);
    }

    /* Défi 5 : le flag s'obtient par injection, pas en lisant le code source */
    char buf[4001];
    const Defi *d = &p.listeDefis[rechercheDichotomique(&p, 5)];
    lireFichier(d->fichier, buf, sizeof buf);
    assert(strstr(buf, d->flag) == NULL);

    /* Défi 6 : on suit les indices (factoriser n, calculer d, déchiffrer) */
    d = &p.listeDefis[rechercheDichotomique(&p, 6)];
    lireFichier(d->fichier, buf, sizeof buf);
    unsigned long long n = strtoull(strstr(buf, "n = ") + 4, NULL, 10);
    unsigned long long e = strtoull(strstr(buf, "e = ") + 4, NULL, 10);
    unsigned long long q = 2, prive = 1;
    while (n % q) q++;
    unsigned long long phi = (q - 1) * (n / q - 1);
    while (prive * e % phi != 1) prive++;
    char clair[50] = "", *c = strstr(buf, "\nc = ") + 5, *fin;
    for (size_t k = 0; k < sizeof clair - 1; k++, c = fin) {
        unsigned long long m = 1, v = strtoull(c, &fin, 10);
        if (fin == c) break;
        for (unsigned long long i = 0; i < prive; i++) m = m * v % n;
        clair[k] = (char)m;
    }
    assert(strcmp(clair, d->flag) == 0);
    libererPlateforme(&p);
}

/* Vecteurs de référence FIPS 180-2 */
static void verifierSha256(const char *message, const char *attendu)
{
    unsigned char h[32];
    char hex[65];
    sha256((const unsigned char *)message, strlen(message), h);
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", h[i]);
    assert(strcmp(hex, attendu) == 0);
}

static void testSha256(void)
{
    verifierSha256("", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    verifierSha256("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    verifierSha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
                   "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

static void testAccesAdmin(void)
{
    remove(FICHIER_ADMIN);
    saisir("court\ncourt\n");                    assert(!accesAdmin());   /* trop court */
    saisir("MotDePasse1\nMotDePasse2\n");        assert(!accesAdmin());   /* confirmation différente */
    saisir("MotDePasse1\nMotDePasse1\n");        assert(accesAdmin());    /* création */

    char buf[200];
    lireFichier(FICHIER_ADMIN, buf, sizeof buf);
    assert(strstr(buf, "MotDePasse1") == NULL);

    saisir("MotDePasse1\n");                     assert(accesAdmin());
    saisir("motdepasse1\n");                     assert(!accesAdmin());
    saisir("\n");                                assert(!accesAdmin());
    saisir("");                                  assert(!accesAdmin());   /* fin de fichier */

    ecrireFichier(FICHIER_ADMIN, "");            /* fichier abîmé : accès refusé, pas de re-création */
    saisir("MotDePasse1\nMotDePasse1\n");        assert(!accesAdmin());
}

static void testModifierEtRecharger(void)
{
    Plateforme p;
    initPlateforme(&p);
    remove(FICHIER_DEFIS);
    assert(!chargerDefis(&p));                   /* pas de fichier : défis par défaut */
    chargerDefisParDefaut(&p);

    /* ID, titre, catégorie, difficulté (4 refusé puis 3), flag, points, fichier, 3 indices */
    saisir("2\nNouveau titre\n\n4\n3\nCTF{nouveau}\n99\n-\n3\n\nIndice modifié\nIndice ajouté\n");
    modifierDefi(&p);
    libererPlateforme(&p);

    assert(chargerDefis(&p));
    assert(p.nbDefis == 6);
    const Defi *d = &p.listeDefis[rechercheDichotomique(&p, 2)];
    assert(strcmp(d->titre, "Nouveau titre") == 0);
    assert(strcmp(d->categorie, "Crypto") == 0);                 /* entrée vide = inchangé */
    assert(d->difficulte == 3 && d->points == 99);
    assert(strcmp(d->flag, "CTF{nouveau}") == 0);
    assert(d->fichier[0] == '\0');
    assert(d->nbIndices == 3);
    assert(strstr(d->indices[0], "Chaque lettre") != NULL);
    assert(strcmp(d->indices[1], "Indice modifié") == 0);
    assert(strcmp(d->indices[2], "Indice ajouté") == 0);

    saisir("2\n\n\n\n\n\n\n0\n");                                 /* suppression des indices */
    modifierDefi(&p);
    saisir("7\nAjout\nWeb\n1\nCTF{x}\n5\n1\n\nAide\n");
    ajouterDefi(&p);
    libererPlateforme(&p);
    assert(chargerDefis(&p));
    assert(p.nbDefis == 7);
    assert(p.listeDefis[rechercheDichotomique(&p, 2)].nbIndices == 0);
    assert(strcmp(p.listeDefis[rechercheDichotomique(&p, 7)].indices[0], "Aide") == 0);
    libererPlateforme(&p);

    ecrireFichier(FICHIER_DEFIS, "2\n1 1 10 0\nTitre\nWeb\nCTF{a}\n\n2 1");   /* fichier tronqué */
    assert(!chargerDefis(&p));
    assert(p.nbDefis == 0);
}

/* Les lettres accentuées (2 octets) ne doivent pas décaler les colonnes. */
static void testLargeurAffichee(void)
{
    assert(nbCaracteres("") == 0);
    assert(nbCaracteres("Web") == 3);
    assert(nbCaracteres("Décodage oublié") == 15);
    assert(nbCaracteres("■□□") == 3);
}

/* Le terminal et l'interface web écrivent les mêmes fichiers : aucun ne doit effacer l'autre. */
static void testDonneesPartagees(void)
{
    Plateforme terminal, web;
    initPlateforme(&terminal);
    initPlateforme(&web);
    remove(FICHIER_DEFIS);
    ecrireFichier(FICHIER_JOUEURS, "1\nalice\n0 0\n");
    actualiser(&terminal);
    actualiser(&web);

    ouvrirDonnees(&web);                          /* bob s'inscrit sur le web... */
    inscrireJoueur(&web, "bob");
    sauvegarderJoueurs(&web);
    fermerDonnees();

    saisir("1\n1\nCTF{html_comment_leak}\n");      /* ...pendant qu'alice joue dans le terminal */
    jouerDefi(&terminal, "alice");

    actualiser(&web);
    assert(web.nbJoueurs == 2);
    assert(trouverJoueur(&web, "bob") >= 0);
    assert(web.listeJoueurs[trouverJoueur(&web, "alice")].score == 10);

    libererPlateforme(&terminal);
    libererPlateforme(&web);
}

/* Envoie une requête au serveur web (sans réseau) ; vérifie le code HTTP et un extrait de la réponse. */
static void requete(const char *ligne, const char *enTetes, const char *corps, int code, const char *attendu)
{
    char req[4096];
    Tampon rep = { 0 };
    snprintf(req, sizeof req, "%s HTTP/1.1\r\n%s\r\n%s", ligne, enTetes, corps);
    traiter(req, &rep);
    if (atoi(rep.txt + 9) != code || !strstr(rep.txt, attendu))
        fprintf(stderr, "%s [%s]\n  attendu : %d %s\n  obtenu  : %s\n", ligne, corps, code, attendu, rep.txt);
    assert(atoi(rep.txt + 9) == code);
    assert(strstr(rep.txt, attendu) != NULL);
    assert(strstr(rep.txt, "CTF{caesar_shift_3}") == NULL || strstr(ligne, "/api/admin") || strstr(ligne, "/api/defi"));
    free(rep.txt);
}

#define HOTE "Host: 127.0.0.1:8080\r\n"
#define POSTE HOTE "x-cyberquest: 1\r\n"

static void testWeb(void)
{
    remove(FICHIER_JOUEURS);
    remove(FICHIER_DEFIS);
    remove(FICHIER_ADMIN);

    /* Joueur */
    requete("GET /api/etat", HOTE, "", 200, "\"joueur\":null");
    requete("POST /api/inscription", POSTE, "pseudo=Ren%C3%A9e+%22X%22", 200, "{}");
    requete("POST /api/inscription", POSTE, "pseudo=Ren%C3%A9e+%22X%22", 409, "erreur");
    requete("POST /api/inscription", POSTE, "pseudo=", 409, "erreur");
    requete("POST /api/inscription", POSTE, "pseudo=+%0A+", 409, "erreur");
    requete("POST /api/inscription", POSTE, "pseudo=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 400, "trop long");
    requete("GET /api/etat?pseudo=Ren%C3%A9e+%22X%22", HOTE, "", 200, "{\"pseudo\":\"Renée \\\"X\\\"\",\"score\":0}");
    requete("POST /api/flag", POSTE, "pseudo=Ren%C3%A9e+%22X%22&id=2&flag=faux", 200, "\"faux\"");
    requete("POST /api/flag", POSTE, "pseudo=Ren%C3%A9e+%22X%22&id=2&flag=CTF%7Bcaesar_shift_3%7D", 200, "\"ok\"");
    requete("POST /api/flag", POSTE, "pseudo=Ren%C3%A9e+%22X%22&id=2&flag=CTF%7Bcaesar_shift_3%7D", 200, "\"deja\"");
    requete("POST /api/flag", POSTE, "pseudo=inconnu&id=2&flag=x", 404, "erreur");
    requete("POST /api/flag", POSTE, "pseudo=Ren%C3%A9e+%22X%22&id=99&flag=x", 404, "erreur");
    requete("GET /api/etat?pseudo=Ren%C3%A9e+%22X%22", HOTE, "", 200, "\"score\":15");
    requete("GET /api/indice?id=2&n=1", HOTE, "", 200, "décalage de 3");
    requete("GET /api/indice?id=2&n=2", HOTE, "", 404, "erreur");
    requete("GET /api/indice?id=2&n=-1", HOTE, "", 404, "erreur");

    /* Un saut de ligne ne doit pas injecter de lignes dans joueurs.dat */
    requete("POST /api/inscription", POSTE, "pseudo=eve%0A999+0%0Afaux", 200, "{}");
    requete("GET /api/etat", HOTE, "", 200, "\"pseudo\":\"eve 999 0 faux\",\"score\":0");

    /* Administration */
    requete("POST /api/admin", POSTE, "mdp=court&confirmation=court", 400, "8");
    requete("POST /api/defi", POSTE, "mdp=MotDePasse1&id=7&nouveau=1&titre=T&categorie=Web&difficulte=1&points=5&flag=f", 403, "erreur");
    requete("POST /api/admin", POSTE, "mdp=MotDePasse1&confirmation=MotDePasse2", 400, "erreur");
    requete("POST /api/admin", POSTE, "mdp=MotDePasse1&confirmation=MotDePasse1", 200, "CTF{caesar_shift_3}");
    requete("POST /api/admin", POSTE, "mdp=MotDePasse2&confirmation=MotDePasse2", 403, "erreur");
    requete("POST /api/defi", POSTE, "mdp=non&id=1&titre=Pirate&categorie=Web&difficulte=1&points=5&flag=f", 403, "erreur");
    requete("POST /api/defi", POSTE, "mdp=MotDePasse1&nouveau=1&id=2&titre=T&categorie=Web&difficulte=1&points=5&flag=f", 409, "erreur");
    requete("POST /api/defi", POSTE, "mdp=MotDePasse1&id=42&titre=T&categorie=Web&difficulte=1&points=5&flag=f", 404, "erreur");
    requete("POST /api/defi", POSTE, "mdp=MotDePasse1&id=1&titre=T&categorie=Web&difficulte=4&points=5&flag=f", 400, "erreur");
    requete("POST /api/defi", POSTE, "mdp=MotDePasse1&id=1&titre=T&categorie=Web&difficulte=1&points=5&flag=f&fichier=admin.dat", 400, "challenges/");
    requete("POST /api/defi", POSTE, "mdp=MotDePasse1&id=1&titre=&categorie=Web&difficulte=1&points=5&flag=f", 400, "erreur");
    requete("POST /api/defi", POSTE, "mdp=MotDePasse1&id=1&titre=Modifi%C3%A9&categorie=Web&difficulte=3&points=70&flag=CTF%7Bn%7D"
            "&fichier=challenges%2Fdefi1_page.html&indice0=un&indice1=deux&indice2=trois", 200, "[\"un\",\"deux\",\"trois\"]");
    requete("POST /api/defi", POSTE, "mdp=MotDePasse1&nouveau=1&id=7&titre=Ajout&categorie=Web&difficulte=1&points=5&flag=f", 200, "\"titre\":\"Ajout\"");
    requete("GET /api/etat", HOTE, "", 200, "{\"id\":1,\"titre\":\"Modifié\",\"categorie\":\"Web\",\"difficulte\":3,\"points\":70,\"indices\":3,\"fichier\":\"challenges/defi1_page.html\",\"resolu\":false}");

    /* Fichiers : seulement web/ et challenges/ */
    requete("GET /challenges/defi2_message.txt", HOTE, "", 200, "text/plain; charset=utf-8");
    requete("GET /challenges/intranet.css", HOTE, "", 200, "text/css");
    requete("GET /challenges/defi4_crackme.bin", HOTE, "", 200, "application/octet-stream");
    requete("GET /joueurs.dat", HOTE, "", 404, "");
    requete("GET /challenges/../main.c", HOTE, "", 404, "");
    requete("GET /challenges/%2e%2e/main.c", HOTE, "", 404, "");
    requete("GET /challenges/..%5cmain.c", HOTE, "", 404, "");
    requete("GET /challenges/", HOTE, "", 404, "");
    requete("GET /challenges/CON", HOTE, "", 404, "");

    /* Un autre site ouvert dans le navigateur ne doit pas pouvoir agir */
    requete("POST /api/inscription", HOTE, "pseudo=csrf", 403, "");
    requete("GET /api/etat", "Host: pirate.example:8080\r\n", "", 403, "");
    requete("GET /api/etat", "", "", 403, "");
    requete("DELETE /api/etat", HOTE, "", 405, "");
    requete("n'importe quoi", "", "", 403, "");
}

int main(void)
{
    testFichiersDesDefis();
    testLargeurAffichee();
    testSha256();
    testAccesAdmin();
    testModifierEtRecharger();
    testDonneesPartagees();
    testWeb();
    remove(FICHIER_JOUEURS);
    remove(FICHIER_ADMIN);
    remove(FICHIER_DEFIS);
    freopen("test_saisie.txt", "w", stdin);      /* libère le fichier avant de le supprimer (Windows) */
    fclose(stdin);
    remove("test_saisie.txt");
    puts("Tous les tests passent.");
    return 0;
}
