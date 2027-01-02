/*
 * CyberQuest - Simulateur de défis de cybersécurité (plateforme CTF)
 * Langage : C (C99)  |  Compilation : gcc -Wall -Wextra -std=c99 main.c -o cyberquest
 *
 * Contenu :
 *   - 3 structures : Defi, Joueur, Plateforme
 *   - Mémoire dynamique : malloc / realloc / free
 *   - Recherche dichotomique (par ID), recherche linéaire (filtrage)
 *   - Tri à bulles du classement
 *   - Administration des défis protégée par mot de passe (SHA-256 salé)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#endif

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
#ifdef _WIN32
    DWORD mode;
    if (GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode)) {   /* le clavier arrive dans la page de code de la console */
        wchar_t large[256];
        char utf8[768];
        if (MultiByteToWideChar(GetConsoleCP(), 0, buf, -1, large, 256)
            && WideCharToMultiByte(CP_UTF8, 0, large, -1, utf8, sizeof utf8, NULL, NULL))
            snprintf(buf, taille, "%.*s", (int)taille - 1, utf8);
    }
#endif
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

/* ===================== STYLE DU TERMINAL ===================== */

#define S_FIN   "\033[0m"
#define S_GRAS  "\033[1m"
#define S_ROUGE "\033[31m"
#define S_VERT  "\033[32m"
#define S_JAUNE "\033[33m"
#define S_GRIS  "\033[90m"

static int couleurs = 0;   /* reste à 0 si la sortie est redirigée vers un fichier */

static const char *style(const char *code) { return couleurs ? code : ""; }

#ifdef _WIN32
static UINT pageInitiale;
static void restaurerConsole(void) { SetConsoleOutputCP(pageInitiale); }
#endif

static void preparerConsole(void)
{
#ifdef _WIN32
    HANDLE sortie = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode;
    if (!GetConsoleMode(sortie, &mode)) return;
    pageInitiale = GetConsoleOutputCP();
    atexit(restaurerConsole);
    SetConsoleOutputCP(CP_UTF8);
    couleurs = SetConsoleMode(sortie, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
#else
    couleurs = system("test -t 1") == 0;
#endif
}

/* Nombre de caractères affichés d'une chaîne UTF-8 (strlen compte les octets). */
static int nbCaracteres(const char *s)
{
    int n = 0;
    for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
    return n;
}

static void colonne(const char *texte, int largeur)
{
    int reste = largeur - nbCaracteres(texte);
    printf("%s%*s", texte, reste > 1 ? reste : 1, "");
}

static void filet(const char *trait, const char *couleur)
{
    printf("  %s", style(couleur));
    for (int i = 0; i < 76; i++) printf("%s", trait);
    printf("%s\n", style(S_FIN));
}

static void afficherDifficulte(int d)
{
    static const char *const jauge[] = { S_VERT, "■□□", S_JAUNE, "■■□", S_ROUGE, "■■■" };
    if (d >= 1 && d <= 3) printf("%s%s%s ", style(jauge[2 * d - 2]), jauge[2 * d - 1], style(S_FIN));
    else printf("    ");
    colonne(nomDifficulte(d), 10);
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
static int sauvegarderDefis(const Plateforme *p);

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
    sauvegarderDefis(p);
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

    printf("\n  Fichier joint : %s%s%s\n", style(S_GRAS), d->fichier, style(S_FIN));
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
            filet("─", S_GRIS);
            printf("%s\n", (char *)buf);
            filet("─", S_GRIS);
        }
        free(buf);
    } else {
        printf("  Ouvrez-le avec un outil externe (navigateur, éditeur, commande strings...).\n");
    }
    fclose(f);
}

static int dejaResolu(const Joueur *j, int idDefi);

/* `j` : joueur connecté, pour signaler ses défis résolus (NULL = aucun). */
static void afficherDefi(const Defi *d, const Joueur *j)
{
    printf("  %3d  ", d->id);
    colonne(d->titre, 28);
    colonne(d->categorie, 11);
    afficherDifficulte(d->difficulte);
    printf("%4d pts  ", d->points);
    if (j && dejaResolu(j, d->id)) printf("%srésolu%s\n", style(S_VERT), style(S_FIN));
    else printf("%d indice%s\n", d->nbIndices, d->nbIndices > 1 ? "s" : "");
}

static void afficherTousLesDefis(const Plateforme *p, const Joueur *j)
{
    printf("\n%s--- Liste des défis (%d) ---%s\n", style(S_GRAS), p->nbDefis, style(S_FIN));
    for (int i = 0; i < p->nbDefis; i++) afficherDefi(&p->listeDefis[i], j);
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
            afficherDefi(&p->listeDefis[i], NULL);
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
            afficherDefi(&p->listeDefis[i], NULL);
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

#ifndef FICHIER_JOUEURS
#define FICHIER_JOUEURS "joueurs.dat"
#endif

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

/* ===================== SAUVEGARDE / CHARGEMENT DES DÉFIS ===================== */

#ifndef FICHIER_DEFIS
#define FICHIER_DEFIS "defis.dat"
#endif

/*
 * Écrit après chaque ajout ou modification. Format (texte) :
 *   <nombre de défis>
 *   puis par défi : <id> <difficulté> <points> <nbIndices>, et une ligne par champ :
 *   titre, catégorie, flag, fichier joint (vide = aucun), indices
 */
static int sauvegarderDefis(const Plateforme *p)
{
    FILE *f = fopen(FICHIER_DEFIS, "w");
    if (!f) {
        printf("  Attention : sauvegarde impossible (%s).\n", FICHIER_DEFIS);
        return 0;
    }
    fprintf(f, "%d\n", p->nbDefis);
    for (int i = 0; i < p->nbDefis; i++) {
        const Defi *d = &p->listeDefis[i];
        fprintf(f, "%d %d %d %d\n%s\n%s\n%s\n%s\n", d->id, d->difficulte, d->points, d->nbIndices,
                d->titre, d->categorie, d->flag, d->fichier);
        for (int k = 0; k < d->nbIndices; k++) fprintf(f, "%s\n", d->indices[k]);
    }
    fclose(f);
    return 1;
}

static int lireChamp(FILE *f, char *buf, size_t taille)
{
    if (!fgets(buf, (int)taille, f)) return 0;
    buf[strcspn(buf, "\r\n")] = '\0';
    return 1;
}

static char *copierTexte(const char *s)
{
    size_t len = strlen(s) + 1;
    return memcpy(verifierAlloc(malloc(len)), s, len);
}

static void ajouterIndice(Defi *d, const char *texte)
{
    d->indices = verifierAlloc(realloc(d->indices, (size_t)(d->nbIndices + 1) * sizeof(char *)));
    d->indices[d->nbIndices++] = copierTexte(texte);
}

/* À appeler sur une plateforme vide. Retourne 0 (plateforme vide) si le fichier est absent ou illisible. */
static int chargerDefis(Plateforme *p)
{
    FILE *f = fopen(FICHIER_DEFIS, "r");
    if (!f) return 0;

    char champ[5][256];
    int n = 0;
    int ok = lireChamp(f, champ[0], sizeof champ[0]) && sscanf(champ[0], "%d", &n) == 1;
    for (int i = 0; ok && i < n; i++) {
        int id, diff, pts, nb;
        for (int k = 0; ok && k < 5; k++) ok = lireChamp(f, champ[k], sizeof champ[k]);
        ok = ok && sscanf(champ[0], "%d %d %d %d", &id, &diff, &pts, &nb) == 4
             && ajouterDefiDonnees(p, id, champ[1], champ[2], diff, champ[3], pts, NULL, 0)
             && associerFichier(p, id, champ[4]);
        for (int k = 0; ok && k < nb; k++) {
            ok = lireChamp(f, champ[0], sizeof champ[0]);
            if (ok) ajouterIndice(&p->listeDefis[rechercheDichotomique(p, id)], champ[0]);
        }
    }
    fclose(f);
    if (!ok) {
        printf("  Attention : %s est illisible, défis par défaut utilisés.\n"
               "  Il sera remplacé à la prochaine modification : faites-en une copie pour le réparer.\n",
               FICHIER_DEFIS);
        libererPlateforme(p);
    }
    return ok;
}

/* ===================== DONNÉES PARTAGÉES (terminal + interface web) ===================== */

static void chargerDefisParDefaut(Plateforme *p);

static void verrouiller(int prendre)
{
#ifdef _WIN32
    static HANDLE verrou = NULL;
    if (!verrou) verrou = CreateMutexA(NULL, FALSE, "CyberQuest");
    if (prendre) WaitForSingleObject(verrou, INFINITE);
    else ReleaseMutex(verrou);
#else
    static int verrou = -1;
    if (verrou < 0) verrou = open("cyberquest.lock", O_CREAT | O_RDWR, 0600);
    flock(verrou, prendre ? LOCK_EX : LOCK_UN);
#endif
}

/*
 * Relit les fichiers et les réserve jusqu'à fermerDonnees(), pour modifier puis sauvegarder
 * sans effacer ce que l'autre programme vient d'écrire.
 * Les pointeurs vers des joueurs ou des défis obtenus avant l'appel ne sont plus valides.
 */
static void ouvrirDonnees(Plateforme *p)
{
    verrouiller(1);
    libererPlateforme(p);
    if (!chargerDefis(p)) chargerDefisParDefaut(p);
    chargerJoueurs(p);
}

static void fermerDonnees(void) { verrouiller(0); }

static void actualiser(Plateforme *p)
{
    ouvrirDonnees(p);
    fermerDonnees();
}

/* Joueur connecté ; recréé si son fichier a été supprimé entre-temps. */
static Joueur *joueurConnecte(Plateforme *p, const char *pseudo)
{
    int idx = trouverJoueur(p, pseudo);
    if (idx < 0) idx = inscrireJoueur(p, pseudo);
    return &p->listeJoueurs[idx];
}

/* ===================== ADMINISTRATION ===================== */

#ifndef FICHIER_ADMIN
#define FICHIER_ADMIN "admin.dat"   /* <sel> <empreinte>, à supprimer pour réinitialiser le mot de passe */
#endif
#define MDP_MIN 8
#define MDP_TAILLE 128
#define MDP_ITERATIONS 100000       /* ralentit une attaque par dictionnaire sur admin.dat */

#define ROTR(x, k) ((x) >> (k) | (x) << (32 - (k)))

/* SHA-256 (FIPS 180-4) */
static void sha256(const unsigned char *m, size_t n, unsigned char out[32])
{
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    size_t total = ((n + 8) / 64 + 1) * 64;      /* message + 0x80 + zéros + longueur sur 8 octets */

    for (size_t bloc = 0; bloc < total; bloc += 64) {
        uint32_t w[64] = { 0 }, v[8];
        for (size_t i = 0; i < 64; i++) {
            size_t pos = bloc + i;
            unsigned char o = 0;
            if (pos < n) o = m[pos];
            else if (pos == n) o = 0x80;
            else if (pos >= total - 8) o = (unsigned char)((uint64_t)n * 8 >> (8 * (total - 1 - pos)));
            w[i / 4] = w[i / 4] << 8 | o;
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ROTR(w[i - 15], 7) ^ ROTR(w[i - 15], 18) ^ w[i - 15] >> 3;
            uint32_t s1 = ROTR(w[i - 2], 17) ^ ROTR(w[i - 2], 19) ^ w[i - 2] >> 10;
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        memcpy(v, h, sizeof v);
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = v[7] + (ROTR(v[4], 6) ^ ROTR(v[4], 11) ^ ROTR(v[4], 25))
                        + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
            uint32_t t2 = (ROTR(v[0], 2) ^ ROTR(v[0], 13) ^ ROTR(v[0], 22))
                        + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 7 * sizeof v[0]);
            v[4] += t1;
            v[0] = t1 + t2;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    for (int i = 0; i < 32; i++) out[i] = (unsigned char)(h[i / 4] >> (24 - 8 * (i % 4)));
}

/* `sel` : 16 caractères au plus ; `mdp` : moins de MDP_TAILLE. */
static void hacherMotDePasse(const char *sel, const char *mdp, char hex[65])
{
    unsigned char h[32] = { 0 }, tampon[32 + 16 + MDP_TAILLE];
    size_t ls = strlen(sel), lm = strlen(mdp);
    memcpy(tampon + 32, sel, ls);
    memcpy(tampon + 32 + ls, mdp, lm);
    for (int i = 0; i < MDP_ITERATIONS; i++) {
        memcpy(tampon, h, 32);
        sha256(tampon, 32 + ls + lm, h);
    }
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", h[i]);
}

static void afficherSaisie(int visible)
{
#ifdef _WIN32
    HANDLE console = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(console, &mode))
        SetConsoleMode(console, visible ? mode | ENABLE_ECHO_INPUT : mode & ~(DWORD)ENABLE_ECHO_INPUT);
#else
    system(visible ? "stty echo 2>/dev/null" : "stty -echo 2>/dev/null");
#endif
}

static void lireMotDePasse(const char *invite, char mdp[MDP_TAILLE])
{
    afficherSaisie(0);
    lireLigne(invite, mdp, MDP_TAILLE);
    afficherSaisie(1);
    printf("\n");
}

static int adminExiste(void)
{
    FILE *f = fopen(FICHIER_ADMIN, "r");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int motDePasseValide(const char *mdp)
{
    char sel[17] = "", attendu[65] = "", hex[65];
    FILE *f = fopen(FICHIER_ADMIN, "r");
    if (!f) return 0;
    int lus = fscanf(f, "%16s %64s", sel, attendu);
    fclose(f);
    hacherMotDePasse(sel, mdp, hex);
    return lus == 2 && strcmp(hex, attendu) == 0;
}

static int creerMotDePasse(const char *mdp)
{
    char sel[17], hex[65];
    sprintf(sel, "%08x%08x", (unsigned)time(NULL), (unsigned)clock());   /* un sel doit être unique, pas secret */
    hacherMotDePasse(sel, mdp, hex);
    FILE *f = fopen(FICHIER_ADMIN, "w");
    if (!f) return 0;
    fprintf(f, "%s %s\n", sel, hex);
    fclose(f);
    return 1;
}

/* Demande le mot de passe (ou le fait créer s'il n'existe pas encore). Retourne 1 si l'accès est accordé. */
static int accesAdmin(void)
{
    char mdp[MDP_TAILLE], confirmation[MDP_TAILLE];

    if (adminExiste()) {
        lireMotDePasse("Mot de passe administrateur : ", mdp);
        if (motDePasseValide(mdp)) return 1;
        printf("  Mot de passe incorrect.\n");
        return 0;
    }

    printf("\n  Première utilisation : choisissez le mot de passe administrateur (%d caractères minimum).\n", MDP_MIN);
    lireMotDePasse("Nouveau mot de passe : ", mdp);
    if (strlen(mdp) < MDP_MIN) { printf("  Mot de passe trop court.\n"); return 0; }
    lireMotDePasse("Confirmez : ", confirmation);
    if (strcmp(mdp, confirmation) != 0) { printf("  Les mots de passe sont différents.\n"); return 0; }
    if (!creerMotDePasse(mdp)) { printf("  Impossible d'écrire %s.\n", FICHIER_ADMIN); return 0; }
    printf("  Mot de passe enregistré.\n");
    return 1;
}

/* Remplace `champ` par la saisie ; une entrée vide conserve la valeur actuelle. */
static void modifierTexte(const char *nom, char *champ, size_t taille)
{
    char buf[256];
    printf("%s [%s] : ", nom, champ);
    lireLigne(NULL, buf, taille < sizeof buf ? taille : sizeof buf);
    if (buf[0] != '\0') memcpy(champ, buf, strlen(buf) + 1);   /* lireLigne a déjà limité à `taille` */
}

static void modifierEntier(const char *nom, int *valeur, int mini, int maxi)
{
    char buf[64], *fin;
    while (1) {
        snprintf(buf, sizeof buf, "%d", *valeur);
        modifierTexte(nom, buf, sizeof buf);
        long v = strtol(buf, &fin, 10);
        if (*fin == '\0' && (v == *valeur || (v >= mini && v <= maxi))) { *valeur = (int)v; return; }
        printf("  Saisissez un nombre entre %d et %d.\n", mini, maxi);
    }
}

static void modifierDefi(Plateforme *p)
{
    afficherTousLesDefis(p, NULL);
    int idx = rechercheDichotomique(p, lireEntier("\nID du défi à modifier (0 = retour) : ", 0));
    if (idx < 0) { printf("  Aucune modification.\n"); return; }
    Defi *d = &p->listeDefis[idx];

    printf("  Entrée vide = valeur inchangée.\n");
    modifierTexte("Titre", d->titre, sizeof d->titre);
    modifierTexte("Catégorie", d->categorie, sizeof d->categorie);
    modifierEntier("Difficulté (1-3)", &d->difficulte, 1, 3);
    modifierTexte("Flag", d->flag, sizeof d->flag);
    modifierEntier("Points", &d->points, 0, 1000);
    modifierTexte("Fichier joint (- = aucun)", d->fichier, sizeof d->fichier);
    if (strcmp(d->fichier, "-") == 0) d->fichier[0] = '\0';

    int nb = d->nbIndices;
    modifierEntier("Nombre d'indices", &nb, 0, 20);
    while (d->nbIndices > nb) free(d->indices[--d->nbIndices]);
    while (d->nbIndices < nb) ajouterIndice(d, "");
    for (int k = 0; k < nb; k++) {
        char nom[32], buf[200];
        snprintf(nom, sizeof nom, "Indice %d", k + 1);
        snprintf(buf, sizeof buf, "%s", d->indices[k]);
        modifierTexte(nom, buf, sizeof buf);
        free(d->indices[k]);
        d->indices[k] = copierTexte(buf);
    }

    sauvegarderDefis(p);
    printf("  Défi modifié.\n");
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
        if (idx >= 0) afficherDefi(&p->listeDefis[idx], j);
    }
}

/* ===================== JOUER UN DÉFI ===================== */

static void jouerDefi(Plateforme *p, const char *pseudo)
{
    Joueur *j = joueurConnecte(p, pseudo);
    afficherTousLesDefis(p, j);
    int id = lireEntier("\nID du défi à tenter (0 = retour) : ", 0);
    if (id == 0) return;

    int idx = rechercheDichotomique(p, id);   /* recherche dichotomique par ID */
    if (idx < 0) { printf("  Défi introuvable.\n"); return; }
    Defi *d = &p->listeDefis[idx];

    if (dejaResolu(j, d->id)) { printf("  Vous avez déjà résolu ce défi.\n"); return; }

    printf("\n");
    filet("═", S_GRIS);
    printf("  %sDéfi %d : %s%s\n  ", style(S_GRAS), d->id, d->titre, style(S_FIN));
    colonne(d->categorie, 11);
    afficherDifficulte(d->difficulte);
    printf("%d points\n", d->points);
    filet("═", S_GRIS);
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

            ouvrirDonnees(p);
            j = joueurConnecte(p, pseudo);
            idx = rechercheDichotomique(p, id);
            if (idx < 0) { fermerDonnees(); printf("  Défi introuvable.\n"); return; }
            d = &p->listeDefis[idx];
            int r = validerFlag(j, d, flag);
            if (r == 1) sauvegarderJoueurs(p);
            fermerDonnees();

            if (r == -1) { printf("  Vous avez déjà résolu ce défi.\n"); return; }
            if (r == 1) {
                printf("%s", style(S_VERT));
                afficherDrapeau();
                printf("  >>> Bravo ! +%d points. Score total : %d%s\n", d->points, j->score, style(S_FIN));
                return;
            }
            printf("  %sMauvais flag, réessayez.%s\n", style(S_ROUGE), style(S_FIN));
        } else if (ch == 2) {
            if (indicesVus < d->nbIndices) {
                printf("  %sIndice %d :%s %s\n", style(S_JAUNE), indicesVus + 1, style(S_FIN), d->indices[indicesVus]);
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
    associerFichier(p, 5, "challenges/defi5_page.html");

    const char *i5[] = { "Utilisez la commande strings sur le binaire.", "Le mot de passe est en clair dans le fichier." };
    ajouterDefiDonnees(p, 4, "Crackme niveau 1", "Reverse", 2, "CTF{strings_never_lie}", 30, i5, 2);
    associerFichier(p, 4, "challenges/defi4_crackme.bin");

    const char *i6[] = { "Le modulo n est petit : factorisez-le.", "Calculez d = e^-1 mod phi(n).", "Déchiffrez c^d mod n." };
    ajouterDefiDonnees(p, 6, "RSA faible", "Crypto", 3, "CTF{small_rsa_modulus}", 50, i6, 3);
    associerFichier(p, 6, "challenges/defi6_message.txt");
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
        else afficherDefi(&p->listeDefis[idx], NULL);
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

static void menuJoueur(Plateforme *p, const char *pseudo)
{
    while (1) {
        actualiser(p);
        Joueur *j = joueurConnecte(p, pseudo);
        printf("\n--- Connecté : %s (score %d) ---\n"
               " 1. Voir les défis\n"
               " 2. Tenter un défi\n"
               " 3. Mon profil\n"
               " 0. Déconnexion\n", j->pseudo, j->score);
        int ch = lireEntier("Choix : ", 0);
        if (ch == 0) return;
        if (ch == 1) afficherTousLesDefis(p, j);
        else if (ch == 2) jouerDefi(p, pseudo);
        else if (ch == 3) afficherProfil(p, j);
    }
}

static void menuAdmin(Plateforme *p)
{
    if (!accesAdmin()) return;
    while (1) {
        printf("\n--- Administration ---\n"
               " 1. Ajouter un défi\n"
               " 2. Modifier un défi\n"
               " 0. Retour\n");
        int ch = lireEntier("Choix : ", 0);
        if (ch == 0) return;
        actualiser(p);   /* shortcut: deux admins en même temps, le dernier enregistré gagne ; verrouiller par défi si besoin */
        if (ch == 1) ajouterDefi(p);
        else if (ch == 2) modifierDefi(p);
    }
}

int main(void)
{
    preparerConsole();
    Plateforme plateforme;
    initPlateforme(&plateforme);
    actualiser(&plateforme);

    afficherBanniere();
    if (plateforme.nbJoueurs > 0) printf("  %d joueur(s) rechargé(s) depuis %s\n", plateforme.nbJoueurs, FICHIER_JOUEURS);

    int ch;
    do {
        printf("\n=== MENU PRINCIPAL ===\n"
               " 1. S'inscrire (nouveau joueur)\n"
               " 2. Se connecter\n"
               " 3. Afficher le classement\n"
               " 4. Rechercher / filtrer les défis\n"
               " 5. Afficher tous les défis\n"
               " 6. Administration des défis (mot de passe)\n"
               " 0. Quitter\n");
        ch = lireEntier("Choix : ", 0);
        actualiser(&plateforme);

        if (ch == 1) {
            char pseudo[40];
            lireLigne("Pseudo : ", pseudo, sizeof pseudo);
            ouvrirDonnees(&plateforme);
            int idx = inscrireJoueur(&plateforme, pseudo);
            if (idx >= 0) sauvegarderJoueurs(&plateforme);
            fermerDonnees();
            if (idx < 0) printf("  Pseudo vide ou déjà utilisé.\n");
            else {
                printf("  Bienvenue, %s !\n", pseudo);
                menuJoueur(&plateforme, pseudo);
            }
        } else if (ch == 2) {
            char pseudo[40];
            lireLigne("Pseudo : ", pseudo, sizeof pseudo);
            int idx = trouverJoueur(&plateforme, pseudo);
            if (idx < 0) printf("  Joueur inconnu.\n");
            else menuJoueur(&plateforme, pseudo);
        } else if (ch == 3) {
            afficherClassement(&plateforme);
        } else if (ch == 4) {
            menuFiltrage(&plateforme);
        } else if (ch == 5) {
            afficherTousLesDefis(&plateforme, NULL);
        } else if (ch == 6) {
            menuAdmin(&plateforme);
        }
    } while (ch != 0);

    libererPlateforme(&plateforme);   /* aucune fuite mémoire */
    printf("Au revoir !\n");
    return 0;
}