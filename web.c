/*
 * CyberQuest - interface web (HTML/CSS/JS dans web/), en plus du terminal (main.c)
 * Compilation : gcc -Wall -Wextra -std=c99 web.c -o cyberquest_web -lws2_32   (-lws2_32 : Windows seulement)
 * Lancement   : depuis le dossier du projet, puis http://127.0.0.1:8080/
 *
 * Petit serveur HTTP local, accessible depuis cet ordinateur uniquement. Il réutilise les fonctions
 * de main.c et les mêmes fichiers : le terminal et le web peuvent être ouverts en même temps.
 * Les flags ne sont envoyés au navigateur qu'à l'administrateur.
 */

#ifdef _WIN32
#include <winsock2.h>   /* avant windows.h, inclus par main.c */
#else
#include <netinet/in.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define SOCKET int
#define INVALID_SOCKET (-1)
#define closesocket close
#endif
#include <ctype.h>
#include <stdarg.h>
#include <sys/stat.h>

#define main cyberquest_main
#include "main.c"
#undef main

/* ===================== CONSTRUCTION DES RÉPONSES ===================== */

typedef struct {
    char *txt;            /* toujours terminé par '\0' */
    size_t taille, capacite;
} Tampon;

static void ajouterOctets(Tampon *t, const void *src, size_t n)
{
    if (t->taille + n + 1 > t->capacite) {
        t->capacite = (t->taille + n + 1) * 2;
        t->txt = verifierAlloc(realloc(t->txt, t->capacite));
    }
    memcpy(t->txt + t->taille, src, n);
    t->taille += n;
    t->txt[t->taille] = '\0';
}

/* Pour les textes courts et les nombres (512 octets au plus) ; les données passent par ecrireJson. */
static void ecrire(Tampon *t, const char *format, ...)
{
    char buf[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof buf, format, args);
    va_end(args);
    ajouterOctets(t, buf, strlen(buf));
}

static void ecrireJson(Tampon *t, const char *s)
{
    ecrire(t, "\"");
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') ecrire(t, "\\%c", *s);
        else if ((unsigned char)*s < 32) ecrire(t, "\\u%04x", *s);
        else ajouterOctets(t, s, 1);
    }
    ecrire(t, "\"");
}

static void repondre(Tampon *rep, int code, const char *type, const Tampon *corps)
{
    ecrire(rep, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nCache-Control: no-store\r\n"
                "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n",
           code, code == 200 ? "OK" : "Erreur", type, (unsigned long)corps->taille);
    if (corps->taille > 0) ajouterOctets(rep, corps->txt, corps->taille);
}

static void erreur(Tampon *rep, int code, const char *message)
{
    Tampon corps = { 0 };
    ecrire(&corps, "{\"erreur\":");
    ecrireJson(&corps, message);
    ecrire(&corps, "}");
    repondre(rep, code, "application/json", &corps);
    free(corps.txt);
}

/* ===================== LECTURE DES REQUÊTES ===================== */

static int enTete(const char *req, const char *nom, char *val, size_t taille)
{
    size_t ln = strlen(nom);
    val[0] = '\0';
    for (const char *l = strstr(req, "\r\n"); l && strncmp(l, "\r\n\r\n", 4) != 0; l = strstr(l + 2, "\r\n")) {
        const char *c = l + 2;
        size_t i = 0;
        while (i < ln && tolower((unsigned char)c[i]) == tolower((unsigned char)nom[i])) i++;
        if (i < ln || c[ln] != ':') continue;
        c += ln + 1;
        c += strspn(c, " ");
        size_t n = strcspn(c, "\r\n");
        if (n >= taille) return 0;
        memcpy(val, c, n);
        val[n] = '\0';
        return 1;
    }
    return 0;
}

/*
 * Décode un paramètre de la forme a=1&b=2. Retourne 1 si trouvé, 0 si absent, -1 si trop long.
 * Les caractères de contrôle deviennent des espaces : les fichiers .dat ont une valeur par ligne.
 */
static int parametre(const char *src, const char *nom, char *val, size_t taille)
{
    size_t ln = strlen(nom), n = 0;
    val[0] = '\0';
    while (strncmp(src, nom, ln) != 0 || src[ln] != '=') {
        src = strchr(src, '&');
        if (!src) return 0;
        src++;
    }
    for (src += ln + 1; *src && *src != '&'; src++) {
        int c = (unsigned char)*src;
        if (c == '+') c = ' ';
        else if (c == '%' && isxdigit((unsigned char)src[1]) && isxdigit((unsigned char)src[2])) {
            char hex[3] = { src[1], src[2], '\0' };
            c = (int)strtol(hex, NULL, 16);
            src += 2;
        }
        if (n + 1 >= taille) { val[n] = '\0'; return -1; }
        val[n++] = (char)(c < 32 || c == 127 ? ' ' : c);
    }
    val[n] = '\0';
    return 1;
}

static int parametreEntier(const char *src, const char *nom)
{
    char buf[10], *fin;   /* 9 chiffres au plus : tient toujours dans un int */
    if (parametre(src, nom, buf, sizeof buf) != 1) return -1;
    long v = strtol(buf, &fin, 10);
    return fin != buf && *fin == '\0' ? (int)v : -1;
}

/* ===================== FICHIERS (web/ et challenges/ uniquement) ===================== */

static int cheminAutorise(const char *chemin)
{
    struct stat st;
    return (strncmp(chemin, "web/", 4) == 0 || strncmp(chemin, "challenges/", 11) == 0)
        && !strstr(chemin, "..") && !strpbrk(chemin, "\\:")
        && stat(chemin, &st) == 0 && S_ISREG(st.st_mode);
}

static void envoyerFichier(const char *chemin, Tampon *rep)
{
    FILE *f = cheminAutorise(chemin) ? fopen(chemin, "rb") : NULL;
    if (!f) { erreur(rep, 404, "Page ou fichier introuvable."); return; }

    Tampon corps = { 0 };
    char bloc[4096];
    size_t n;
    while ((n = fread(bloc, 1, sizeof bloc, f)) > 0) ajouterOctets(&corps, bloc, n);
    fclose(f);

    const char *type = "application/octet-stream";
    if (finitPar(chemin, ".html")) type = "text/html; charset=utf-8";
    else if (finitPar(chemin, ".css")) type = "text/css; charset=utf-8";
    else if (finitPar(chemin, ".js")) type = "text/javascript; charset=utf-8";
    else if (finitPar(chemin, ".txt")) type = "text/plain; charset=utf-8";
    repondre(rep, 200, type, &corps);
    free(corps.txt);
}

/* ===================== API : JOUEUR ===================== */

/* Tout ce que l'interface affiche, sans les flags ni le texte des indices. */
static void apiEtat(Plateforme *p, const char *src, Tampon *corps)
{
    char pseudo[40];
    parametre(src, "pseudo", pseudo, sizeof pseudo);
    trierClassement(p);
    int idx = trouverJoueur(p, pseudo);
    const Joueur *j = idx >= 0 ? &p->listeJoueurs[idx] : NULL;

    ecrire(corps, "{\"admin\":%s,\"joueur\":", adminExiste() ? "true" : "false");
    if (j) {
        ecrire(corps, "{\"pseudo\":");
        ecrireJson(corps, j->pseudo);
        ecrire(corps, ",\"score\":%d}", j->score);
    } else ecrire(corps, "null");

    ecrire(corps, ",\"defis\":[");
    for (int i = 0; i < p->nbDefis; i++) {
        const Defi *d = &p->listeDefis[i];
        ecrire(corps, "%s{\"id\":%d,\"titre\":", i ? "," : "", d->id);
        ecrireJson(corps, d->titre);
        ecrire(corps, ",\"categorie\":");
        ecrireJson(corps, d->categorie);
        ecrire(corps, ",\"difficulte\":%d,\"points\":%d,\"indices\":%d,\"fichier\":", d->difficulte, d->points, d->nbIndices);
        ecrireJson(corps, d->fichier);
        ecrire(corps, ",\"resolu\":%s}", j && dejaResolu(j, d->id) ? "true" : "false");
    }

    ecrire(corps, "],\"classement\":[");
    for (int i = 0; i < p->nbJoueurs; i++) {
        ecrire(corps, "%s{\"pseudo\":", i ? "," : "");
        ecrireJson(corps, p->listeJoueurs[i].pseudo);
        ecrire(corps, ",\"score\":%d,\"resolus\":%d}", p->listeJoueurs[i].score, p->listeJoueurs[i].nbDefisResolus);
    }
    ecrire(corps, "]}");
}

static void apiInscription(Plateforme *p, const char *src, Tampon *corps, Tampon *rep)
{
    char pseudo[40];
    if (parametre(src, "pseudo", pseudo, sizeof pseudo) < 0) { erreur(rep, 400, "Pseudo trop long."); return; }
    if (!pseudo[strspn(pseudo, " ")] || inscrireJoueur(p, pseudo) < 0) { erreur(rep, 409, "Pseudo vide ou déjà utilisé."); return; }
    if (!sauvegarderJoueurs(p)) { erreur(rep, 500, "Sauvegarde impossible."); return; }
    ecrire(corps, "{}");
}

static void apiFlag(Plateforme *p, const char *src, Tampon *corps, Tampon *rep)
{
    char pseudo[40], flag[80];
    parametre(src, "pseudo", pseudo, sizeof pseudo);
    parametre(src, "flag", flag, sizeof flag);
    int j = trouverJoueur(p, pseudo), d = rechercheDichotomique(p, parametreEntier(src, "id"));
    if (j < 0) { erreur(rep, 404, "Joueur inconnu."); return; }
    if (d < 0) { erreur(rep, 404, "Défi introuvable."); return; }

    int r = validerFlag(&p->listeJoueurs[j], &p->listeDefis[d], flag);
    if (r == 1 && !sauvegarderJoueurs(p)) { erreur(rep, 500, "Sauvegarde impossible."); return; }
    ecrire(corps, "{\"resultat\":\"%s\"}", r == 1 ? "ok" : r == 0 ? "faux" : "deja");
}

static void apiIndice(const Plateforme *p, const char *src, Tampon *corps, Tampon *rep)
{
    int d = rechercheDichotomique(p, parametreEntier(src, "id")), n = parametreEntier(src, "n");
    if (d < 0 || n < 0 || n >= p->listeDefis[d].nbIndices) { erreur(rep, 404, "Plus d'indices disponibles."); return; }
    ecrire(corps, "{\"texte\":");
    ecrireJson(corps, p->listeDefis[d].indices[n]);
    ecrire(corps, "}");
}

/* ===================== API : ADMINISTRATION ===================== */

static int adminAutorise(const char *src, Tampon *rep)
{
    char mdp[MDP_TAILLE];
    if (parametre(src, "mdp", mdp, sizeof mdp) == 1 && motDePasseValide(mdp)) return 1;
    erreur(rep, 403, "Mot de passe incorrect.");
    return 0;
}

/* Liste complète, flags et indices compris. */
static void listerDefisAdmin(const Plateforme *p, Tampon *corps)
{
    ecrire(corps, "{\"defis\":[");
    for (int i = 0; i < p->nbDefis; i++) {
        const Defi *d = &p->listeDefis[i];
        ecrire(corps, "%s{\"id\":%d,\"difficulte\":%d,\"points\":%d,\"titre\":", i ? "," : "", d->id, d->difficulte, d->points);
        ecrireJson(corps, d->titre);
        ecrire(corps, ",\"categorie\":");
        ecrireJson(corps, d->categorie);
        ecrire(corps, ",\"flag\":");
        ecrireJson(corps, d->flag);
        ecrire(corps, ",\"fichier\":");
        ecrireJson(corps, d->fichier);
        ecrire(corps, ",\"indices\":[");
        for (int k = 0; k < d->nbIndices; k++) {
            if (k) ecrire(corps, ",");
            ecrireJson(corps, d->indices[k]);
        }
        ecrire(corps, "]}");
    }
    ecrire(corps, "]}");
}

/* Connexion de l'administrateur ; crée le mot de passe à la première utilisation. */
static void apiAdmin(const Plateforme *p, const char *src, Tampon *corps, Tampon *rep)
{
    if (!adminExiste()) {
        char mdp[MDP_TAILLE], confirmation[MDP_TAILLE], message[80];
        int lu = parametre(src, "mdp", mdp, sizeof mdp);
        parametre(src, "confirmation", confirmation, sizeof confirmation);
        if (lu != 1 || strlen(mdp) < MDP_MIN) {
            snprintf(message, sizeof message, "Le mot de passe doit avoir entre %d et %d caractères.", MDP_MIN, MDP_TAILLE - 1);
            erreur(rep, 400, message);
            return;
        }
        if (strcmp(mdp, confirmation) != 0) { erreur(rep, 400, "Les mots de passe sont différents."); return; }
        if (!creerMotDePasse(mdp)) { erreur(rep, 500, "Impossible d'enregistrer le mot de passe."); return; }
    } else if (!adminAutorise(src, rep)) return;
    listerDefisAdmin(p, corps);
}

/* Ajoute (nouveau=1) ou modifie un défi. Rien n'est enregistré si un champ est refusé. */
static void apiDefi(Plateforme *p, const char *src, Tampon *corps, Tampon *rep)
{
    char titre[60], categorie[30], flag[50], fichier[120], nom[20], texte[200];
    if (!adminAutorise(src, rep)) return;

    int id = parametreEntier(src, "id"), difficulte = parametreEntier(src, "difficulte"), points = parametreEntier(src, "points");
    if (id <= 0 || difficulte < 1 || difficulte > 3 || points < 0 || points > 1000) {
        erreur(rep, 400, "ID, difficulté ou points (0 à 1000) invalides.");
        return;
    }
    if (parametre(src, "titre", titre, sizeof titre) != 1 || !titre[0]
        || parametre(src, "categorie", categorie, sizeof categorie) != 1 || !categorie[0]
        || parametre(src, "flag", flag, sizeof flag) != 1 || !flag[0]) {
        erreur(rep, 400, "Le titre, la catégorie et le flag sont obligatoires, et ne doivent pas être trop longs.");
        return;
    }
    if (parametre(src, "fichier", fichier, sizeof fichier) < 0
        || (fichier[0] && (strncmp(fichier, "challenges/", 11) != 0 || !cheminAutorise(fichier)))) {
        erreur(rep, 400, "Fichier introuvable : placez-le d'abord dans le dossier challenges/.");
        return;
    }

    int existe = rechercheDichotomique(p, id) >= 0, nouveau = parametreEntier(src, "nouveau") == 1;
    if (nouveau && existe) { erreur(rep, 409, "Cet ID existe déjà."); return; }
    if (!nouveau && !existe) { erreur(rep, 404, "Défi introuvable."); return; }
    if (nouveau) ajouterDefiDonnees(p, id, titre, categorie, difficulte, flag, points, NULL, 0);

    Defi *d = &p->listeDefis[rechercheDichotomique(p, id)];
    strcpy(d->titre, titre);               /* mêmes tailles que dans Defi, vérifiées par parametre() */
    strcpy(d->categorie, categorie);
    strcpy(d->flag, flag);
    strcpy(d->fichier, fichier);
    d->difficulte = difficulte;
    d->points = points;
    while (d->nbIndices > 0) free(d->indices[--d->nbIndices]);
    for (int k = 0; ; k++) {
        snprintf(nom, sizeof nom, "indice%d", k);
        int lu = parametre(src, nom, texte, sizeof texte);
        if (lu == 0) break;
        if (lu < 0) { erreur(rep, 400, "Un indice est trop long."); return; }
        ajouterIndice(d, texte);
    }
    if (!sauvegarderDefis(p)) { erreur(rep, 500, "Sauvegarde impossible."); return; }
    listerDefisAdmin(p, corps);
}

/* ===================== AIGUILLAGE ===================== */

static void api(const char *route, const char *src, int post, Tampon *rep)
{
    Plateforme p;
    Tampon corps = { 0 };
    initPlateforme(&p);
    ouvrirDonnees(&p);

    if (!post && strcmp(route, "etat") == 0) apiEtat(&p, src, &corps);
    else if (!post && strcmp(route, "indice") == 0) apiIndice(&p, src, &corps, rep);
    else if (post && strcmp(route, "inscription") == 0) apiInscription(&p, src, &corps, rep);
    else if (post && strcmp(route, "flag") == 0) apiFlag(&p, src, &corps, rep);
    else if (post && strcmp(route, "admin") == 0) apiAdmin(&p, src, &corps, rep);
    else if (post && strcmp(route, "defi") == 0) apiDefi(&p, src, &corps, rep);
    else erreur(rep, 404, "Action inconnue.");

    fermerDonnees();
    libererPlateforme(&p);
    if (rep->taille == 0) repondre(rep, 200, "application/json", &corps);
    free(corps.txt);
}

static void traiter(const char *req, Tampon *rep)
{
    char hote[64], garde[8], methode[8] = "", cible[1024] = "", chemin[1024], tmp[1030];

    /* Ces deux contrôles empêchent un autre site ouvert dans le navigateur d'utiliser l'API. */
    enTete(req, "Host", hote, sizeof hote);
    if (strncmp(hote, "127.0.0.1:", 10) != 0 && strncmp(hote, "localhost:", 10) != 0) { erreur(rep, 403, "Hôte refusé."); return; }
    sscanf(req, "%7s %1023s", methode, cible);
    int post = strcmp(methode, "POST") == 0;
    if (post && !enTete(req, "X-CyberQuest", garde, sizeof garde)) { erreur(rep, 403, "Requête refusée."); return; }
    if (!post && strcmp(methode, "GET") != 0) { erreur(rep, 405, "Méthode non prise en charge."); return; }

    char *params = strchr(cible, '?');
    if (params) *params++ = '\0';

    if (strncmp(cible, "/api/", 5) == 0) {
        const char *corps = strstr(req, "\r\n\r\n");
        const char *src = post ? (corps ? corps + 4 : "") : (params ? params : "");
        api(cible + 5, src, post, rep);
    } else if (strcmp(cible, "/") == 0) {
        ecrire(rep, "HTTP/1.1 302 Found\r\nLocation: /web/index.html\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    } else {
        snprintf(tmp, sizeof tmp, "f=%s", cible[0] == '/' ? cible + 1 : cible);   /* décode les %XX avant le contrôle du chemin */
        parametre(tmp, "f", chemin, sizeof chemin);
        envoyerFichier(chemin, rep);
    }
}

/* ===================== SERVEUR ===================== */

#ifndef SANS_MAIN_WEB

#define PORT 8080
#define MAX_CLIENTS 30

/* Lit une requête complète, y répond et ferme la connexion. */
static void servir(SOCKET client)
{
    static char req[65536];
    size_t n = 0;
    int complete = 0;

#ifdef _WIN32
    DWORD delai = 2000;
#else
    struct timeval delai = { 2, 0 };
#endif
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char *)&delai, sizeof delai);   /* un client muet ne bloque pas les autres */

    while (!complete && n < sizeof req - 1) {
        int lus = (int)recv(client, req + n, (int)(sizeof req - 1 - n), 0);
        if (lus <= 0) break;
        n += (size_t)lus;
        req[n] = '\0';
        char longueur[12];
        const char *corps = strstr(req, "\r\n\r\n");
        if (corps) {
            enTete(req, "Content-Length", longueur, sizeof longueur);
            complete = (size_t)(req + n - (corps + 4)) >= strtoul(longueur, NULL, 10);
        }
    }
    if (complete) {
        Tampon rep = { 0 };
        traiter(req, &rep);
        for (size_t envoyes = 0; envoyes < rep.taille; ) {
            int e = (int)send(client, rep.txt + envoyes, (int)(rep.taille - envoyes), 0);
            if (e <= 0) break;
            envoyes += (size_t)e;
        }
        free(rep.txt);
    }
    closesocket(client);
}

static void ouvrirNavigateur(const char *url)
{
#ifdef _WIN32
    ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
#else
    char commande[128];
    snprintf(commande, sizeof commande, "(xdg-open %s || open %s) >/dev/null 2>&1 &", url, url);
    if (system(commande) != 0) printf("  Ouvrez cette adresse dans votre navigateur.\n");
#endif
}

int main(void)
{
    preparerConsole();
    if (!cheminAutorise("web/index.html")) {
        printf("Dossier web/ introuvable : lancez le programme depuis le dossier du projet.\n");
        return 1;
    }
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { printf("Réseau indisponible.\n"); return 1; }
#else
    signal(SIGPIPE, SIG_IGN);   /* navigateur fermé pendant une réponse */
#endif

    SOCKET serveur = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in adresse = { 0 };
    adresse.sin_family = AF_INET;
    adresse.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   /* cet ordinateur uniquement */
    int port = PORT;
    for (; port < PORT + 10; port++) {                  /* port déjà pris : on essaie le suivant */
        adresse.sin_port = htons((unsigned short)port);
        if (bind(serveur, (struct sockaddr *)&adresse, sizeof adresse) == 0) break;
    }
    if (port == PORT + 10 || listen(serveur, 16) != 0) { printf("Aucun port libre entre %d et %d.\n", PORT, PORT + 9); return 1; }

    char url[40];
    snprintf(url, sizeof url, "http://127.0.0.1:%d/", port);
    afficherBanniere();
    printf("\n  Interface web : %s\n  Laissez cette fenêtre ouverte. Ctrl+C pour arrêter.\n", url);
    fflush(stdout);
    ouvrirNavigateur(url);

    /* Les navigateurs ouvrent des connexions d'avance sans rien envoyer : on ne lit que celles qui ont des données. */
    SOCKET clients[MAX_CLIENTS];
    int nb = 0;
    while (1) {
        fd_set lecture;
        SOCKET max = serveur;
        FD_ZERO(&lecture);
        FD_SET(serveur, &lecture);
        for (int i = 0; i < nb; i++) {
            FD_SET(clients[i], &lecture);
            if (clients[i] > max) max = clients[i];
        }
        if (select((int)max + 1, &lecture, NULL, NULL, NULL) < 0) continue;

        for (int i = nb - 1; i >= 0; i--) {
            if (!FD_ISSET(clients[i], &lecture)) continue;
            servir(clients[i]);
            clients[i] = clients[--nb];
        }
        if (FD_ISSET(serveur, &lecture)) {
            SOCKET client = accept(serveur, NULL, NULL);
            if (client == INVALID_SOCKET) continue;
            if (nb == MAX_CLIENTS) { closesocket(clients[0]); clients[0] = clients[--nb]; }
            clients[nb++] = client;
        }
    }
}

#endif
