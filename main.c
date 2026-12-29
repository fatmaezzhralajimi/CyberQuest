/*
 * CyberQuest - Simulateur de défis de cybersécurité (plateforme CTF)
 * Langage : C (C99)  |  Compilation : gcc -Wall -Wextra -std=c99 main.c -o cyberquest
 *
 * Contenu :
 *   - 3 structures : Defi, Joueur, Plateforme
 *   - Mémoire dynamique : malloc / realloc / free
 *   - Recherche dichotomique (par ID), recherche linéaire (filtrage)
 *   - Tri à bulles du classement
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ===================== STRUCTURES ===================== */

typedef struct {
    int id;
    char titre[60];
    char categorie[30];   /* Crypto, Web, Reverse, ... */
    int difficulte;       /* 1: Facile, 2: Moyen, 3: Difficile */
    char flag[50];        /* Réponse valide */
    int nbIndices;
    char **indices;       /* Tableau dynamique de chaînes */
    int points;
    char fichier[120];    /* Chemin du fichier joint (vide = aucun) */
} Defi;

typedef struct {
    char pseudo[40];
    int score;
    int nbDefisResolus;
    int *defisResolusIDs; /* Tableau dynamique des IDs résolus */
} Joueur;

typedef struct {
    Defi *listeDefis;     /* Tableau dynamique, TRIÉ par id croissant */
    int nbDefis;
    Joueur *listeJoueurs;
    int nbJoueurs;
} Plateforme;

/* ===================== OUTILS DE SAISIE ===================== */

/* Lit une ligne de façon sûre et enlève le '\n'. Retourne 0 en cas de fin de fichier. */
static int lireLigne(const char *invite, char *buf, size_t taille)
{
    if (invite) printf("%s", invite);
    buf[0] = '\0';                                 /* buffer toujours initialisé (même en fin de fichier) */
    if (!fgets(buf, (int)taille, stdin)) return 0;
    size_t n = strlen(buf);
    if (n > 0 && buf[n - 1] == '\n') {
        buf[n - 1] = '\0';
    } else {
        int c;                                  /* ligne trop longue : on vide le reste */
        while ((c = getchar()) != '\n' && c != EOF) { }
    }
    return 1;
}

/* Lit un entier. En cas de fin de fichier, retourne `defaut`. */
static int lireEntier(const char *invite, int defaut)
{
    char buf[64];
    char *fin;
    while (1) {
        if (!lireLigne(invite, buf, sizeof buf)) return defaut;
        long v = strtol(buf, &fin, 10);
        if (fin != buf && *fin == '\0') return (int)v;
        printf("  Entrée invalide, veuillez saisir un nombre.\n");
    }
}

static void *verifierAlloc(void *p)
{
    if (!p) {
        fprintf(stderr, "Erreur fatale : mémoire insuffisante.\n");
        exit(EXIT_FAILURE);
    }
    return p;
}

static const char *nomDifficulte(int d)
{
    switch (d) {
        case 1: return "Facile";
        case 2: return "Moyen";
        case 3: return "Difficile";
        default: return "?";
    }
}

/* ===================== ASCII ART ===================== */

/* Police 5x5 pour le titre (lettres de "CYBERQUST"). */
static const char *const FONT[9][5] = {
    /* C */ { " ####", "#    ", "#    ", "#    ", " ####" },
    /* Y */ { "#   #", " # # ", "  #  ", "  #  ", "  #  " },
    /* B */ { "#### ", "#   #", "#### ", "#   #", "#### " },
    /* E */ { "#####", "#    ", "#### ", "#    ", "#####" },
    /* R */ { "#### ", "#   #", "#### ", "#  # ", "#   #" },
    /* Q */ { " ### ", "#   #", "# # #", "#  # ", " ## #" },
    /* U */ { "#   #", "#   #", "#   #", "#   #", " ### " },
    /* S */ { " ####", "#    ", " ### ", "    #", "#### " },
    /* T */ { "#####", "  #  ", "  #  ", "  #  ", "  #  " }
};

static void afficherBanniere(void)
{
    const char *mot = "CYBERQUEST";
    const char *ordre = "CYBERQUST";

    printf("\n");
    for (int l = 0; l < 5; l++) {
        printf("  ");
        for (const char *c = mot; *c; c++) {
            const char *g = strchr(ordre, *c);
            printf("%s ", FONT[g - ordre][l]);
        }
        printf("\n");
    }
    printf("  ============================================================\n");
    printf("   [ Simulateur de défis de cybersécurité - Capture The Flag ]\n");
    printf("  ============================================================\n");
}

static void afficherTrophee(void)
{
    puts("          ___________");
    puts("      .--|  _____  |--.");
    puts("      '--| |     | |--'");
    puts("         |_|_____|_|");
    puts("          \\       /");
    puts("           '.___.'");
    puts("             | |");
    puts("           __|_|__");
    puts("          |_______|");
}

static void afficherDrapeau(void)
{
    puts("");
    puts("     |=======>");
    puts("     |=======>   FLAG CAPTURÉ !");
    puts("     |=======>");
    puts("     |");
    puts("    _|_");
}

/* ===================== PLATEFORME : INIT / LIBÉRATION ===================== */

static void initPlateforme(Plateforme *p)
{
    p->listeDefis = NULL;
    p->nbDefis = 0;
    p->listeJoueurs = NULL;
    p->nbJoueurs = 0;
}

static void libererPlateforme(Plateforme *p)
{
    for (int i = 0; i < p->nbDefis; i++) {
        Defi *d = &p->listeDefis[i];
        for (int k = 0; k < d->nbIndices; k++) free(d->indices[k]);
        free(d->indices);
    }
    free(p->listeDefis);

    for (int i = 0; i < p->nbJoueurs; i++) free(p->listeJoueurs[i].defisResolusIDs);
    free(p->listeJoueurs);

    initPlateforme(p);
}

/* ===================== MODULE DÉFIS ===================== */

/* Recherche dichotomique d'un défi par ID (tableau trié). Retourne l'indice ou -1. */
static int rechercheDichotomique(const Plateforme *p, int id)
{
    int bas = 0, haut = p->nbDefis - 1;
    while (bas <= haut) {
        int mid = bas + (haut - bas) / 2;
        if (p->listeDefis[mid].id == id) return mid;
        if (p->listeDefis[mid].id < id) bas = mid + 1;
        else haut = mid - 1;
    }
    return -1;
}

/*
 * Ajoute un défi en conservant le tableau trié par ID (insertion).
 * `indices` : tableau de chaînes copiées (malloc). Retourne 1 si OK, 0 si ID déjà pris.
 */
static int ajouterDefiDonnees(Plateforme *p, int id, const char *titre, const char *cat,
                              int diff, const char *flag, int points,
                              const char *const *indices, int nbIndices)
{
    if (rechercheDichotomique(p, id) != -1) return 0;

    Defi *tmp = realloc(p->listeDefis, (size_t)(p->nbDefis + 1) * sizeof(Defi));
    verifierAlloc(tmp);
    p->listeDefis = tmp;

    /* Trouver la position d'insertion et décaler */
    int pos = p->nbDefis;
    while (pos > 0 && p->listeDefis[pos - 1].id > id) {
        p->listeDefis[pos] = p->listeDefis[pos - 1];
        pos--;
    }

    Defi *d = &p->listeDefis[pos];
    d->id = id;
    snprintf(d->titre, sizeof d->titre, "%s", titre);
    snprintf(d->categorie, sizeof d->categorie, "%s", cat);
    d->difficulte = diff;
    snprintf(d->flag, sizeof d->flag, "%s", flag);
    d->points = points;
    d->fichier[0] = '\0';
    d->nbIndices = nbIndices;
    d->indices = NULL;
    if (nbIndices > 0) {
        d->indices = verifierAlloc(malloc((size_t)nbIndices * sizeof(char *)));
        for (int k = 0; k < nbIndices; k++) {
            size_t len = strlen(indices[k]) + 1;
            d->indices[k] = verifierAlloc(malloc(len));
            memcpy(d->indices[k], indices[k], len);
        }
    }
    p->nbDefis++;
    return 1;
}

static int associerFichier(Plateforme *p, int id, const char *chemin);

/* Ajout interactif d'un défi (menu administrateur). */
static void ajouterDefi(Plateforme *p)
{
    char titre[60], cat[30], flag[50], buf[200];
    int id = lireEntier("ID du défi : ", -1);
    if (id <= 0) { printf("  ID invalide.\n"); return; }
    if (rechercheDichotomique(p, id) != -1) { printf("  Cet ID existe déjà.\n"); return; }

    lireLigne("Titre : ", titre, sizeof titre);
    lireLigne("Catégorie (Web/Crypto/Reverse/...) : ", cat, sizeof cat);
    int diff = lireEntier("Difficulté (1=Facile, 2=Moyen, 3=Difficile) : ", 1);
    if (diff < 1 || diff > 3) { printf("  Difficulté invalide.\n"); return; }
    lireLigne("Flag : ", flag, sizeof flag);
    int pts = lireEntier("Points : ", 0);
    int nb = lireEntier("Nombre d'indices : ", 0);
    if (nb < 0) nb = 0;
    char fichier[120];
    lireLigne("Fichier joint (chemin, vide = aucun) : ", fichier, sizeof fichier);

    char **ind = NULL;
    if (nb > 0) ind = verifierAlloc(malloc((size_t)nb * sizeof(char *)));
    for (int k = 0; k < nb; k++) {
        printf("Indice %d : ", k + 1);
        lireLigne(NULL, buf, sizeof buf);
        size_t len = strlen(buf) + 1;
        ind[k] = verifierAlloc(malloc(len));
        memcpy(ind[k], buf, len);
    }

    ajouterDefiDonnees(p, id, titre, cat, diff, flag, pts, (const char *const *)ind, nb);
    if (fichier[0] != '\0') associerFichier(p, id, fichier);

    for (int k = 0; k < nb; k++) free(ind[k]);   /* copies déjà faites dans le défi */
    free(ind);
    printf("  Défi ajouté.\n");
}

/* Associe un fichier (chemin relatif au dossier du projet) à un défi existant. */
static int associerFichier(Plateforme *p, int id, const char *chemin)
{
    int idx = rechercheDichotomique(p, id);
    if (idx < 0) return 0;
    snprintf(p->listeDefis[idx].fichier, sizeof p->listeDefis[idx].fichier, "%s", chemin);
    return 1;
}

static int finitPar(const char *s, const char *ext)
{
    size_t ls = strlen(s), le = strlen(ext);
    if (le > ls) return 0;
    for (size_t i = 0; i < le; i++) {
        char a = s[ls - le + i], b = ext[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (a != b) return 0;
    }
    return 1;
}

static int estTexte(const unsigned char *b, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (b[i] == 0 || (b[i] < 32 && b[i] != '\n' && b[i] != '\r' && b[i] != '\t')) return 0;
    return 1;
}

/* Affiche le fichier joint : nom, taille et, pour un petit .txt, son contenu. */
static void afficherFichierJoint(const Defi *d)
{
    if (d->fichier[0] == '\0') return;

    printf("\nFichier joint : %s\n", d->fichier);
    FILE *f = fopen(d->fichier, "rb");
    if (!f) {
        printf("  (fichier introuvable : lancez le programme depuis le dossier du projet)\n");
        return;
    }
    fseek(f, 0, SEEK_END);
    long taille = ftell(f);
    rewind(f);
    printf("  Taille : %ld octets\n", taille);

    if (finitPar(d->fichier, ".txt") && taille > 0 && taille <= 4000) {
        unsigned char *buf = verifierAlloc(malloc((size_t)taille + 1));
        size_t lu = fread(buf, 1, (size_t)taille, f);
        buf[lu] = '\0';
        if (estTexte(buf, lu)) {
            printf("  ----- contenu -----\n%s\n  -------------------\n", (char *)buf);
        }
        free(buf);
    } else {
        printf("  Ouvrez-le avec un outil externe (navigateur, éditeur, commande strings...).\n");
    }
    fclose(f);
}

static void afficherDefi(const Defi *d)
{
    printf("  [%3d] %-30s | %-10s | %-9s | %3d pts | %d indice(s)\n",
           d->id, d->titre, d->categorie, nomDifficulte(d->difficulte), d->points, d->nbIndices);
}

static void afficherTousLesDefis(const Plateforme *p)
{
    printf("\n--- Liste des défis (%d) ---\n", p->nbDefis);
    for (int i = 0; i < p->nbDefis; i++) afficherDefi(&p->listeDefis[i]);
}

/* ===================== FILTRAGE (recherche linéaire) ===================== */

static int egalSansCasse(const char *a, const char *b)
{
    while (*a && *b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
        a++; b++;
    }
    return *a == *b;
}

static void filtrerParCategorie(const Plateforme *p, const char *cat)
{
    int trouve = 0;
    printf("\n--- Défis de la catégorie \"%s\" ---\n", cat);
    for (int i = 0; i < p->nbDefis; i++) {
        if (egalSansCasse(p->listeDefis[i].categorie, cat)) {
            afficherDefi(&p->listeDefis[i]);
            trouve++;
        }
    }
    if (!trouve) printf("  Aucun défi trouvé.\n");
}

static void filtrerParDifficulte(const Plateforme *p, int diff)
{
    int trouve = 0;
    printf("\n--- Défis de difficulté %s ---\n", nomDifficulte(diff));
    for (int i = 0; i < p->nbDefis; i++) {
        if (p->listeDefis[i].difficulte == diff) {
            afficherDefi(&p->listeDefis[i]);
            trouve++;
        }
    }
    if (!trouve) printf("  Aucun défi trouvé.\n");
}

/* ===================== MODULE JOUEURS ===================== */

static int trouverJoueur(const Plateforme *p, const char *pseudo)
{
    for (int i = 0; i < p->nbJoueurs; i++)
        if (strcmp(p->listeJoueurs[i].pseudo, pseudo) == 0) return i;
    return -1;
}

/* Retourne l'indice du joueur créé, ou -1 si le pseudo existe déjà / est vide. */
static int inscrireJoueur(Plateforme *p, const char *pseudo)
{
    if (pseudo[0] == '\0') return -1;
    if (trouverJoueur(p, pseudo) != -1) return -1;

    Joueur *tmp = realloc(p->listeJoueurs, (size_t)(p->nbJoueurs + 1) * sizeof(Joueur));
    verifierAlloc(tmp);
    p->listeJoueurs = tmp;

    Joueur *j = &p->listeJoueurs[p->nbJoueurs];
    snprintf(j->pseudo, sizeof j->pseudo, "%s", pseudo);
    j->score = 0;
    j->nbDefisResolus = 0;
    j->defisResolusIDs = NULL;
    return p->nbJoueurs++;
}

static int dejaResolu(const Joueur *j, int idDefi)
{
    for (int i = 0; i < j->nbDefisResolus; i++)
        if (j->defisResolusIDs[i] == idDefi) return 1;
    return 0;
}

/* Ajoute un ID à l'historique des défis résolus du joueur (realloc). */
static void enregistrerResolution(Joueur *j, int idDefi)
{
    int *tmp = realloc(j->defisResolusIDs, (size_t)(j->nbDefisResolus + 1) * sizeof(int));
    verifierAlloc(tmp);
    j->defisResolusIDs = tmp;
    j->defisResolusIDs[j->nbDefisResolus++] = idDefi;
}

/*
 * Vérifie le flag (comparaison exacte).
 * Retourne : 1 = correct (points attribués), 0 = incorrect, -1 = défi déjà résolu.
 */
static int validerFlag(Joueur *j, Defi *d, const char *flag)
{
    if (dejaResolu(j, d->id)) return -1;
    if (strcmp(flag, d->flag) != 0) return 0;

    enregistrerResolution(j, d->id);
    j->score += d->points;
    return 1;
}

/* ===================== SAUVEGARDE / CHARGEMENT DES JOUEURS ===================== */

#define FICHIER_JOUEURS "joueurs.dat"

/*
 * Format du fichier (texte) :
 *   <nombre de joueurs>
 *   <pseudo>
 *   <score> <nbDefisResolus> <id1> <id2> ...
 *   (puis les deux lignes suivantes pour le joueur suivant, etc.)
 */
static int sauvegarderJoueurs(const Plateforme *p)
{
    FILE *f = fopen(FICHIER_JOUEURS, "w");
    if (!f) {
        printf("  Attention : sauvegarde impossible (%s).\n", FICHIER_JOUEURS);
        return 0;
    }
    fprintf(f, "%d\n", p->nbJoueurs);
    for (int i = 0; i < p->nbJoueurs; i++) {
        const Joueur *j = &p->listeJoueurs[i];
        fprintf(f, "%s\n%d %d", j->pseudo, j->score, j->nbDefisResolus);
        for (int k = 0; k < j->nbDefisResolus; k++) fprintf(f, " %d", j->defisResolusIDs[k]);
        fprintf(f, "\n");
    }
    fclose(f);
    return 1;
}

static void finDeLigne(FILE *f)
{
    int c;
    while ((c = fgetc(f)) != '\n' && c != EOF) { }
}

/* Recharge les joueurs depuis le fichier (s'il existe). Retourne le nombre chargé. */
static int chargerJoueurs(Plateforme *p)
{
    FILE *f = fopen(FICHIER_JOUEURS, "r");
    if (!f) return 0;

    int n;
    if (fscanf(f, "%d", &n) != 1) { fclose(f); return 0; }
    finDeLigne(f);

    int charges = 0;
    for (int i = 0; i < n; i++) {
        char pseudo[128];
        int score, nb;
        if (!fgets(pseudo, sizeof pseudo, f)) break;
        pseudo[strcspn(pseudo, "\r\n")] = '\0';
        if (fscanf(f, "%d %d", &score, &nb) != 2) break;

        int idx = inscrireJoueur(p, pseudo);
        for (int k = 0; k < nb; k++) {
            int id;
            if (fscanf(f, "%d", &id) != 1) break;
            if (idx >= 0) enregistrerResolution(&p->listeJoueurs[idx], id);
        }
        finDeLigne(f);
        if (idx >= 0) { p->listeJoueurs[idx].score = score; charges++; }
    }
    fclose(f);
    return charges;
}

/* ===================== CLASSEMENT (tri à bulles) ===================== */

static void trierClassement(Plateforme *p)
{
    int n = p->nbJoueurs;
    int echange = 1;
    for (int i = 0; i < n - 1 && echange; i++) {
        echange = 0;
        for (int k = 0; k < n - 1 - i; k++) {
            if (p->listeJoueurs[k].score < p->listeJoueurs[k + 1].score) {
                Joueur t = p->listeJoueurs[k];
                p->listeJoueurs[k] = p->listeJoueurs[k + 1];
                p->listeJoueurs[k + 1] = t;
                echange = 1;
            }
        }
    }
}

static void afficherClassement(Plateforme *p)
{
    trierClassement(p);
    printf("\n");
    afficherTrophee();
    printf("\n=========== CLASSEMENT ===========\n");
    if (p->nbJoueurs == 0) { printf("  Aucun joueur inscrit.\n"); return; }
    printf("  Rang  Pseudo                Score  Défis\n");
    for (int i = 0; i < p->nbJoueurs; i++)
        printf("  %3d   %-20s %5d  %5d\n", i + 1, p->listeJoueurs[i].pseudo,
               p->listeJoueurs[i].score, p->listeJoueurs[i].nbDefisResolus);
}

static void afficherProfil(const Plateforme *p, const Joueur *j)
{
    printf("\n--- Profil de %s ---\n  Score : %d\n  Défis résolus : %d\n",
           j->pseudo, j->score, j->nbDefisResolus);
    for (int i = 0; i < j->nbDefisResolus; i++) {
        int idx = rechercheDichotomique(p, j->defisResolusIDs[i]);
        if (idx >= 0) afficherDefi(&p->listeDefis[idx]);
    }
}

/* ===================== JOUER UN DÉFI ===================== */

static void jouerDefi(Plateforme *p, Joueur *j)
{
    afficherTousLesDefis(p);
    int id = lireEntier("\nID du défi à tenter (0 = retour) : ", 0);
    if (id == 0) return;

    int idx = rechercheDichotomique(p, id);   /* recherche dichotomique par ID */
    if (idx < 0) { printf("  Défi introuvable.\n"); return; }
    Defi *d = &p->listeDefis[idx];

    if (dejaResolu(j, d->id)) { printf("  Vous avez déjà résolu ce défi.\n"); return; }

    printf("\n=== Défi #%d : %s ===\nCatégorie : %s | Difficulté : %s | %d points\n",
           d->id, d->titre, d->categorie, nomDifficulte(d->difficulte), d->points);
    afficherFichierJoint(d);

    int indicesVus = 0;
    while (1) {
        printf("\n 1. Soumettre un flag\n 2. Demander un indice (%d/%d)\n 0. Retour\n",
               indicesVus, d->nbIndices);
        int ch = lireEntier("Choix : ", 0);
        if (ch == 0) return;
        if (ch == 1) {
            char flag[80];
            if (!lireLigne("Flag : ", flag, sizeof flag)) return;
            int r = validerFlag(j, d, flag);
            if (r == 1) {
                afficherDrapeau();
                printf("  >>> Bravo ! +%d points. Score total : %d\n", d->points, j->score);
                sauvegarderJoueurs(p);
                return;
            }
            printf("  Mauvais flag, réessayez.\n");
        } else if (ch == 2) {
            if (indicesVus < d->nbIndices) {
                printf("  Indice %d : %s\n", indicesVus + 1, d->indices[indicesVus]);
                indicesVus++;
            } else {
                printf("  Plus d'indices disponibles.\n");
            }
        }
    }
}

/* ===================== DONNÉES PAR DÉFAUT ===================== */

static void chargerDefisParDefaut(Plateforme *p)
{
    const char *i1[] = { "Le texte semble encodé en Base64.", "Décodez la chaîne : Q1RGe2Jhc2U2NF9pc19lYXN5fQ==" };
    ajouterDefiDonnees(p, 3, "Décodage Base64", "Crypto", 1, "CTF{base64_is_easy}", 10, i1, 2);
    associerFichier(p, 3, "challenges/defi3_message.txt");

    const char *i2[] = { "Regardez le code source de la page.", "Cherchez un commentaire HTML oublié." };
    ajouterDefiDonnees(p, 1, "Commentaire oublié", "Web", 1, "CTF{html_comment_leak}", 10, i2, 2);
    associerFichier(p, 1, "challenges/defi1_page.html");

    const char *i3[] = { "Chaque lettre est décalée du même nombre de positions.", "Essayez un décalage de 3 (César)." };
    ajouterDefiDonnees(p, 2, "César cherche son flag", "Crypto", 1, "CTF{caesar_shift_3}", 15, i3, 2);
    associerFichier(p, 2, "challenges/defi2_message.txt");

    const char *i4[] = { "Le paramètre 'id' n'est pas filtré.", "Essayez ' OR '1'='1 dans le champ." };
    ajouterDefiDonnees(p, 5, "Injection SQL basique", "Web", 2, "CTF{sql_injection_101}", 25, i4, 2);

    const char *i5[] = { "Utilisez la commande strings sur le binaire.", "Le mot de passe est en clair dans le fichier." };
    ajouterDefiDonnees(p, 4, "Crackme niveau 1", "Reverse", 2, "CTF{strings_never_lie}", 30, i5, 2);
    associerFichier(p, 4, "challenges/defi4_crackme.bin");

    const char *i6[] = { "Le modulo n est petit : factorisez-le.", "Calculez d = e^-1 mod phi(n).", "Déchiffrez c^d mod n." };
    ajouterDefiDonnees(p, 6, "RSA faible", "Crypto", 3, "CTF{small_rsa_modulus}", 50, i6, 3);
}

/* ===================== MENUS ===================== */

static void menuFiltrage(const Plateforme *p)
{
    printf("\n--- Recherche / Filtrage ---\n"
           " 1. Par ID (recherche dichotomique)\n"
           " 2. Par catégorie\n"
           " 3. Par difficulté\n"
           " 0. Retour\n");
    int ch = lireEntier("Choix : ", 0);
    if (ch == 1) {
        int id = lireEntier("ID : ", -1);
        int idx = rechercheDichotomique(p, id);
        if (idx < 0) printf("  Aucun défi avec cet ID.\n");
        else afficherDefi(&p->listeDefis[idx]);
    } else if (ch == 2) {
        char cat[30];
        lireLigne("Catégorie : ", cat, sizeof cat);
        filtrerParCategorie(p, cat);
    } else if (ch == 3) {
        int diff = lireEntier("Difficulté (1-3) : ", 0);
        if (diff < 1 || diff > 3) printf("  Difficulté invalide.\n");
        else filtrerParDifficulte(p, diff);
    }
}

static void menuJoueur(Plateforme *p, int idxJoueur)
{
    while (1) {
        Joueur *j = &p->listeJoueurs[idxJoueur];
        printf("\n--- Connecté : %s (score %d) ---\n"
               " 1. Voir les défis\n"
               " 2. Tenter un défi\n"
               " 3. Mon profil\n"
               " 0. Déconnexion\n", j->pseudo, j->score);
        int ch = lireEntier("Choix : ", 0);
        if (ch == 0) return;
        if (ch == 1) afficherTousLesDefis(p);
        else if (ch == 2) jouerDefi(p, j);
        else if (ch == 3) afficherProfil(p, j);
    }
}

int main(void)
{
    Plateforme plateforme;
    initPlateforme(&plateforme);
    chargerDefisParDefaut(&plateforme);
    int nbCharges = chargerJoueurs(&plateforme);

    afficherBanniere();
    if (nbCharges > 0) printf("  %d joueur(s) rechargé(s) depuis %s\n", nbCharges, FICHIER_JOUEURS);

    int ch;
    do {
        printf("\n=== MENU PRINCIPAL ===\n"
               " 1. S'inscrire (nouveau joueur)\n"
               " 2. Se connecter\n"
               " 3. Afficher le classement\n"
               " 4. Rechercher / filtrer les défis\n"
               " 5. Afficher tous les défis\n"
               " 6. Ajouter un défi (admin)\n"
               " 0. Quitter\n");
        ch = lireEntier("Choix : ", 0);

        if (ch == 1) {
            char pseudo[40];
            lireLigne("Pseudo : ", pseudo, sizeof pseudo);
            int idx = inscrireJoueur(&plateforme, pseudo);
            if (idx < 0) printf("  Pseudo vide ou déjà utilisé.\n");
            else {
                printf("  Bienvenue, %s !\n", pseudo);
                sauvegarderJoueurs(&plateforme);
                
                menuJoueur(&plateforme, idx);
            }
        } else if (ch == 2) {
            char pseudo[40];
            lireLigne("Pseudo : ", pseudo, sizeof pseudo);
            int idx = trouverJoueur(&plateforme, pseudo);
            if (idx < 0) printf("  Joueur inconnu.\n");
            else menuJoueur(&plateforme, idx);
        } else if (ch == 3) {
            afficherClassement(&plateforme);
        } else if (ch == 4) {
            menuFiltrage(&plateforme);
        } else if (ch == 5) {
            afficherTousLesDefis(&plateforme);
        } else if (ch == 6) {
            ajouterDefi(&plateforme);
        }
    } while (ch != 0);

    sauvegarderJoueurs(&plateforme);
    libererPlateforme(&plateforme);   /* aucune fuite mémoire */
    printf("Au revoir !\n");
    return 0;
}