// Appli « Vol auto » du téléphone du jeu, par ViceHook 0.33 ou plus récent. Rien n'est dessiné hors du téléphone.
// Avec un ViceHook plus ancien, le mod marche comme avant, au raccourci. Inclus par vol_pay_n_spray.cpp, dans son namespace.
constexpr uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) h += static_cast<uint8_t>(*s), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
constexpr uint32_t kAppli = joaat("volpaynspray");
constexpr uint64_t kIcone = 0x7F76BAFA77B67264ull;  // APP_ICON_DEFAULT
constexpr uint32_t kCroix = 0x000F, kBoutonA = 0x1000, kBoutonB = 0x2000;
constexpr float kDistanceAuto = 5.0f;
constexpr int kLignes = 4;
HMODULE g_module = nullptr;
#include "icone.h"
#include "icone_vise.h"
#include "vise.h"

using Evenement = void (*)(const char*, const char*, void*);
struct Telephone {
    BOOL (*appAdd)(uint32_t, uint64_t);
    int (*appShown)(uint32_t);
    uint32_t (*focus)();
    BOOL (*screenShow)(int);
    BOOL (*screenOpen)();
    int (*layerBegin)(int);
    void (*layerEnd)();
    void (*boite)(float, float, float, float, uint32_t, uint32_t, int, float, float);  // drawGradient
    int (*abonner)(HMODULE, const char*, Evenement, void*);
    BOOL (*desabonner)(int);
    BOOL (*tenirManette)(HMODULE, const char*, uint32_t);
    void (*tenirTouche)(int);
    int (*changerImage)(const char*, uint64_t, uint32_t, uint32_t, const void*);  // facultatif, comme le suivant
    int (*imagesLues)(int);
} g_tel;
int g_icone = 0;

template <class F> bool trouver(F& f, const char* nom) {
    f = reinterpret_cast<F>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), nom));
    return f != nullptr;
}

void ouvrirAppli(ULONGLONG t) {
    g_app.ouverteA = t;
    g_vitre.note = false;
    g_vitre.perdueA = 0;
    g_app.choix = 0;
    g_app.finie = false;
    g_app.touche = kRien;
    g_app.prochainEtat = 0;
    g_app.ouverte = true;
    dire("");
    noterLocation("appli ouverte (tuile posée %lld fois, icône lue %lld fois)", g_tel.appShown(kAppli), g_icone > 0 ? g_tel.imagesLues(g_icone) : -1);
}

void surChoix(const char*, const char* json, void*) {
    const char* id = std::strstr(json, "\"focused\":");
    if (!id || !std::strstr(json, "\"home\":true")) return;
    const bool nous = std::strtoul(id + 10, nullptr, 10) == kAppli;
    // Le téléphone envoie aussi ce signal quand on appuie sur Retour : il ne doit pas rouvrir l'appli.
    const ULONGLONG t = GetTickCount64();
    if (nous && !g_app.ouverte && t < g_app.retourA + (g_app.retourTenu ? 3000 : 250)) return;
    if (nous && !g_app.ouverte) ouvrirAppli(t);
    g_app.ouverte = nous;
}

void surMission(const char* nom, const char*, void*) { g_app.mission = !std::strcmp(nom, "mission_started"); }

void boite(float y, float h, uint32_t couleur, float x = 0.06f, float l = 0.88f, float rayon = 0.014f) {
    if (g_vise.actif) viseBoite(x, y, l, h, couleur, rayon);
    else g_tel.boite(x, y, l, h, couleur, couleur, 0, rayon, 0.0f);
}
void ecrireTexte(const char* mots, float x, float y, float taille, uint32_t couleur, int cote) {
    if (g_vise.actif) viseTexte(mots, x, y, taille, couleur, cote);
    else drawText(mots, x, y, taille, couleur, cote);
}
int debutCalque(int existant) { return g_vise.actif ? viseDebut() : g_tel.layerBegin(existant > 0 ? existant : 0); }
void finCalque() {
    if (g_vise.actif) g_vise.aEnvoyer = true;
    else g_tel.layerEnd();
}

constexpr uint32_t kFond = 0x12151BFF, kCarte = 0x1E232CFF, kChoisie = 0x343C4AFF, kAccent = 0xFF7AB0FF, kBlanc = 0xFFFFFFFF,
                   kGris = 0xA9B2C0FF, kSombre = 0x12151BFF;

void dessinerNom() {
    g_app.nom = debutCalque(0);
    boite(0.85f, 0.055f, 0x12151BE0, 0.32f, 0.36f);
    ecrireTexte("Vol auto", 0.5f, 0.863f, 0.026f, kBlanc, 1);
    finCalque();
}

void ligne(int n, float y, const char* titre, const char* detail, const char* valeur, bool actif) {
    boite(y, 0.105f, g_app.choix == n ? kChoisie : kCarte);
    if (g_app.choix == n) boite(y + 0.02f, 0.065f, kAccent, 0.06f, 0.012f, 0.0f);
    ecrireTexte(titre, 0.11f, y + 0.018f, 0.030f, kBlanc, 0);
    ecrireTexte(detail, 0.11f, y + 0.060f, 0.023f, kGris, 0);
    ecrireTexte(valeur, 0.90f, y + 0.018f, 0.030f, actif ? kAccent : kGris, 2);
}

// Enregistre de nouveau le calque seulement quand un mot a changé.
void dessinerEcran() {
    char tout[256], sup[16];
    std::snprintf(sup, sizeof sup, "%d %%", g_regl.supplement);
    std::snprintf(tout, sizeof tout, "%d|%d|%d|%d|%d|%s|%s", g_app.choix, g_regl.automatique, g_regl.raccourci, g_regl.supplement,
                  g_app.mission, g_app.etat, g_app.message);
    if (g_app.ecran > 0 && !std::strcmp(tout, g_app.dessine)) return;
    std::snprintf(g_app.dessine, sizeof g_app.dessine, "%s", tout);
    const int calque = debutCalque(g_app.ecran);
    if (calque <= 0) return;
    g_app.ecran = calque;
    boite(0.0f, 1.0f, kFond, 0.0f, 1.0f, 0.0f);
    ecrireTexte("Vol auto", 0.06f, 0.075f, 0.052f, kBlanc, 0);
    ecrireTexte(g_app.etat, 0.06f, 0.145f, 0.026f, kGris, 0);
    const bool vol = g_app.choix == 0;
    boite(0.205f, 0.115f, vol ? kAccent : kCarte);
    ecrireTexte("Voler ce véhicule", 0.5f, 0.243f, 0.036f, vol ? kSombre : kBlanc, 1);
    ligne(1, 0.350f, "Automatique", g_regl.automatique && g_app.mission ? "En pause pendant la mission" : "En approchant du véhicule",
          g_regl.automatique ? "Oui" : "Non", g_regl.automatique);
    ligne(2, 0.470f, "Supplément", "Location volée, au garage", sup, g_regl.supplement > 0);
    ligne(3, 0.590f, "Raccourci J", "Ou LB + croix droite", g_regl.raccourci ? "Oui" : "Non", g_regl.raccourci);
    ecrireTexte(g_app.message, 0.5f, 0.765f, 0.027f, kAccent, 1);
    ecrireTexte("A  Valider", 0.06f, 0.915f, 0.026f, kGris, 0);
    ecrireTexte("B  Retour", 0.94f, 0.915f, 0.026f, kGris, 2);
    finCalque();
}

void preparerAppli() {
    if (!(trouver(g_tel.appAdd, "phoneAppAdd") && trouver(g_tel.appShown, "phoneAppShown") && trouver(g_tel.focus, "phoneFocusedApp") &&
          trouver(g_tel.screenShow, "phoneScreenShow") && trouver(g_tel.screenOpen, "phoneScreenOpen") &&
          trouver(g_tel.layerBegin, "layerBegin") && trouver(g_tel.layerEnd, "layerEnd") && trouver(g_tel.boite, "drawGradient") &&
          trouver(g_tel.abonner, "eventSubscribe") && trouver(g_tel.desabonner, "eventUnsubscribe") &&
          trouver(g_tel.tenirManette, "holdGamePad") && trouver(g_tel.tenirTouche, "blockGameKey"))) {
        noter("appli du téléphone indisponible avec ce ViceHook : raccourci seulement");
        return;
    }
    g_vise.present = g_vise.actif = chercherVise();
    if (g_vise.present) noter("VISE reconnu : écran du téléphone sans son overlay");
    // Le jeu reçoit notre image quand il lit la grise ; ses fichiers ne changent pas. Sans cela, la tuile reste grise.
    if (!g_vise.present && trouver(g_tel.changerImage, "textureSwapAdd") && trouver(g_tel.imagesLues, "textureSwapReads"))
        g_icone = g_tel.changerImage("ttdb_ui.ttpf", kPlaceIcone, kTailleIconeFichier, sizeof kImageIcone, kImageIcone);
    if (!g_vise.present && g_icone <= 0) noter("icône de l'appli : l'image grise du jeu reste");
    g_tel.focus();       // ces deux appels lancent
    g_tel.screenOpen();  // la surveillance du téléphone
    if (!g_vise.present && !g_tel.appAdd(kAppli, kIcone)) {
        noter("appli refusée par ViceHook : raccourci seulement");
        return;
    }
    g_app.abonnements[0] = g_tel.abonner(g_module, "phone_select", surChoix, nullptr);
    g_app.abonnements[1] = g_tel.abonner(g_module, "mission_started", surMission, nullptr);
    g_app.abonnements[2] = g_tel.abonner(g_module, "mission_ended", surMission, nullptr);
    if (!g_vise.present) dessinerNom();  // sous VISE, le téléphone écrit le nom lui-même
    g_app.prete = true;
    noter("appli « Vol auto » ajoutée au téléphone");
}

void retirerAppli() {
    for (int& a : g_app.abonnements) {
        if (a > 0) g_tel.desabonner(a);
        a = 0;
    }
}

void changerSupplement(int pas) {
    g_regl.supplement = (g_regl.supplement / 25 * 25 + pas + 125) % 125;
    garderReglage("supplement", g_regl.supplement);
}

void agir(Touche a, bool aPied) {
    switch (a) {
        case kHaut: g_app.choix = (g_app.choix + kLignes - 1) % kLignes; return;
        case kBas: g_app.choix = (g_app.choix + 1) % kLignes; return;
        case kRetour:
            g_app.ouverte = false;
            // Ce même appui ne doit pas aussi ranger le téléphone, sauf si la voiture est prête.
            g_app.retenirRetour = !g_app.finie;
            g_app.retenirJusque = g_app.finie ? 0 : GetTickCount64() + 300;
            return;
        case kGauche: case kDroite: case kValider_: break;
        default: return;
    }
    if (g_app.choix == 0) {
        if (a != kValider_) return;
        g_app.finie = false;
        if (aPied) g_demande = true;
        dire(aPied ? "Recherche..." : "Descends d'abord du véhicule");
    } else if (g_app.choix == 1) {
        g_regl.automatique = !g_regl.automatique;
        garderReglage("automatique", g_regl.automatique);
        dire(g_regl.automatique ? "Louer sera coupé près des locations" : "");
    } else if (g_app.choix == 2) {
        changerSupplement(a == kGauche ? -25 : 25);
    } else {
        g_regl.raccourci = !g_regl.raccourci;
        garderReglage("raccourci", g_regl.raccourci);
    }
}

// À chaque image, avant le reste.
void suivreAppli(Ped ped, Vehicle actuel, ULONGLONG t) {
    if (!g_app.prete) return;
    const bool telephone = g_tel.screenOpen() != FALSE;
    if (!telephone) g_app.ouverte = false;
    if (g_vise.present && !viseInscrire(kIcone)) {
        noter("appli refusée par VISE : raccourci seulement");
        g_app.prete = false;
        return;
    }
    if (telephone && g_vise.present && viseAppliLancee() && !g_app.ouverte) ouvrirAppli(t);
    const Touche a = g_app.touche;
    g_app.touche = kRien;
    if (g_app.ouverte && a != kRien) agir(a, !actuel.valid());
    if (g_app.retenirRetour && t >= g_app.retenirJusque && (!g_app.retourTenu || t >= g_app.retourA + 3000)) g_app.retenirRetour = false;
    if (g_app.ouverte || (telephone && g_app.retenirRetour)) {
        const bool rendreB = g_app.ouverte && g_app.finie;
        g_tel.tenirManette(g_module, "Vol auto", kCroix | kBoutonA | (rendreB ? 0 : kBoutonB));
        for (int k : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN}) g_tel.tenirTouche(k);
        if (!rendreB) g_tel.tenirTouche(VK_BACK);
    }
    int voulu = 0;
    if (g_app.ouverte) {
        if (t >= g_app.prochainEtat) {
            g_app.prochainEtat = t + 500;
            if (actuel.valid()) {
                std::snprintf(g_app.etat, sizeof g_app.etat, "Tu es déjà dans un véhicule");
            } else {
                const Vehicle v = existe(ped) ? plusProche(ped) : Vehicle{};
                if (v.valid()) std::snprintf(g_app.etat, sizeof g_app.etat, "Véhicule libre à %d m", static_cast<int>(distance(ped, v) + 0.5f));
                else std::snprintf(g_app.etat, sizeof g_app.etat, "Aucun véhicule libre à côté");
            }
        }
        dessinerEcran();
        voulu = g_app.ecran;
    } else if (telephone && g_tel.focus() == kAppli) {
        voulu = g_app.nom;
    }
    if (g_vise.present && !(g_vise.actif && g_app.ouverte)) rendreLaVitre(t);
    if (g_vise.actif) {
        if (viseMontrer(ped, t, g_app.ouverte && voulu)) {
            g_vise.echecs = 0;
            if (g_vise.sansVitre) {
                noter("écran du téléphone introuvable : appli refermée");
                g_vise.sansVitre = g_app.ouverte = false;
            }
            return;
        }
        if (++g_vise.echecs < kEchecsMax) return;
        noter("VISE refuse l'image : retour à son overlay");
        g_vise.actif = false;
        g_app.ecran = g_app.affiche = 0;
        if (g_app.ouverte) dessinerEcran();
        voulu = g_app.ouverte ? g_app.ecran : 0;
    }
    if (voulu != g_app.affiche) {
        const bool ok = g_tel.screenShow(voulu) != FALSE;
        g_app.affiche = voulu;
        if (!ok && voulu) {
            noter("écran du téléphone impossible à dessiner : raccourci seulement");
            g_app.ouverte = g_app.prete = false;
        }
    }
}

// Mode automatique : seulement un véhicule que le jeu réserve, jamais un que le joueur possède ou a déjà conduit.
bool demandeAutomatique(Ped ped, Vehicle actuel, Vehicle cible, ULONGLONG t) {
    if (actuel.valid()) {
        for (const Vehicle& v : g_app.conduites)
            if (v == actuel) return false;
        g_app.conduites[g_app.nbConduites++ % 8] = actuel;
        return false;
    }
    if (!g_regl.automatique || g_app.mission || t < g_app.prochainAuto) return false;
    g_app.prochainAuto = t + 500;
    const Vehicle v = plusProche(ped);
    if (!existe(v) || v == cible || distance(ped, v) > kDistanceAuto || !reserve(verrou(v)) || estEnregistree(v)) return false;
    for (const Vehicle& c : g_app.conduites)
        if (c == v) return false;
    return true;
}
