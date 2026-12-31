// Voitures de location volées : le garage les refuse à cause de la marque « rentalvehicle ».
// On la retire quand le joueur conduit une location volée, puis on prélève un supplément
// quand le garage l'enregistre. Inclus par vol_pay_n_spray.cpp, dans son namespace.

constexpr int kMarqueLocation = 0x34482059;  // joaat("rentalvehicle")
constexpr uint32_t kArgent = 0x7C407083;     // CURRENCY_CASH
constexpr uint32_t kRaisonRetrait = 0x3B8F078A;  // celle que le jeu donne à ses propres retraits
constexpr Fonction kInventaire{0x2EDE700, 0x4807C78731058B48ull}, kInventairePret{0x129270, 0x0A74D28548D08948ull},
    kSommePoche{0xB1EF00, 0x00A0EC8148535756ull}, kFichePoche{0x3338D40, 0x0787E858058B4856ull},
    kTrouverPiles{0x2EC22C0, 0x5756544156415741ull}, kNouvelleTransaction{0x2EC2410, 0x8D48D08928EC8348ull},
    kAjouterRetrait{0x5B66D00, 0xCCCCCCFC21BC8BE9ull}, kValider{0xDAABA0, 0x4820EC8348535756ull},
    kLiberer{0x4D9C130, 0xCCCCCC0000001BE9ull}, kTotalPoche{0xB7C9E0, 0x4D058B4828EC8348ull},
    kTotalBanque{0xB7C910, 0x1D058B4828EC8348ull};  // totaux que le jeu affiche

// Structures de l'inventaire et déroulé du retrait : d'après VISE (cash.cpp, licence MIT) et le jeu (+0x2EC1E50).
struct Pile {  // un emplacement qui contient de l'argent
    uint64_t cle[2], instance[2];
    int64_t montant;
    uint64_t reserve;
    uint32_t id, reserve2;
};
static_assert(sizeof(Pile) == 0x38);
struct alignas(16) ListePiles {
    uint32_t capacite = 4, nb = 0;
    Pile* piles = nullptr;
    Pile place[4] = {};
};
static_assert(offsetof(ListePiles, place) == 0x10);
struct Retrait {
    const void* vtable = nullptr;
    uint64_t zero = 0;
    uint32_t raison = 0, drapeau = 0;
    uint64_t instance[2] = {};
    int64_t montant = 0;
    uint32_t objet = 0, reserve = 0;
};
static_assert(offsetof(Retrait, instance) == 0x18 && offsetof(Retrait, montant) == 0x28 && offsetof(Retrait, objet) == 0x30);

struct Locations {
    Vehicle volee{};       // dernière voiture volée avec le mod
    Vehicle connues[16]{};  // locations volées, supplément encore dû
    unsigned nb = 0;
    unsigned refusNotes = 0;
    ULONGLONG prochaine = 0, prochainSolde = 0;
    int64_t soldes[24] = {};  // un relevé toutes les 250 ms
    ULONGLONG quand[24] = {};  // heure de chaque relevé
    unsigned nbSoldes = 0;
    // Enregistrement en cours :
    int64_t avant = -1, attendu = -1;
    ULONGLONG debut = 0, controle = 0;
} g_loc;

void noterLocation(const char* format, long long a = 0, long long b = 0) {
    char t[200], l[240];
    std::snprintf(t, sizeof t, format, a, b);
    std::snprintf(l, sizeof l, "[Vol Pay'n'Spray] %s", t);
    logLine(l);
}

#include "reserve.h"
#include "traceur.h"

int64_t soldeMoteur() {
    if (!g_jeu) return -1;
    __try {
        for (const Fonction* f : {&kTotalPoche, &kTotalBanque})
            if (*reinterpret_cast<const uint64_t*>(g_jeu + f->rva) != f->octets) return -1;
        const int64_t poche = appeler<int64_t>(kTotalPoche), banque = appeler<int64_t>(kTotalBanque);
        return poche < 0 || banque < 0 ? -1 : poche + banque;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        moteurPerdu();
        return -1;
    }
}

// Secours par les natives ; -1 si l'inventaire n'est pas prêt.
int64_t soldeNatives(Ped ped) {
    const int inv = vh::invoke<int>(0x5C09919CEC2DCB5Dull, ped);  // _INVENTORY_GET_INVENTORY_ID_FROM_PED
    if (inv == -1) return -1;
    int64_t total = 0;
    for (uint32_t poche : {0x96F2DE61u, 0x545AA73Au, 0x3CC9BCDCu}) {
        const int64_t q = vh::invoke<int64_t>(0xF130826A5222E183ull, inv, kArgent, poche);  // _GET_ITEM_QUANTITY_IN_PATHSET
        if (q < 0) return -1;
        total += q;
    }
    return total;
}

// Portefeuille + banque ; -1 si illisible. En v10, les natives seules échouaient en jeu.
int64_t solde(Ped ped) {
    const int64_t s = soldeMoteur();
    return s > 0 ? s : (std::max)(s, soldeNatives(ped));
}

// Retrait par une transaction du jeu : banque d'abord, puis portefeuille. Tout ou rien.
// Rend 0 si la transaction est acceptée, sinon l'étape qui a échoué.
int depenser(int64_t montant) {
    if (!g_jeu || montant <= 0) return 1;
    __try {
        for (const Fonction* f : {&kInventaire, &kInventairePret, &kSommePoche, &kFichePoche, &kTrouverPiles,
                                  &kNouvelleTransaction, &kAjouterRetrait, &kValider, &kLiberer})
            if (*reinterpret_cast<const uint64_t*>(g_jeu + f->rva) != f->octets) return 2;
        uint8_t* inv = appeler<uint8_t*>(kInventaire);
        if (!inv) return 3;
        const uint64_t requete = *reinterpret_cast<uint64_t*>(inv + 0x198);
        if (requete < 0x10000 ||
            !appeler<uint32_t>(kInventairePret, *reinterpret_cast<uint32_t*>(inv + 0x0C), *reinterpret_cast<uint64_t*>(inv + 0x10)))
            return 4;

        // D'abord la liste complète des retraits, sans rien toucher.
        Retrait retraits[32];
        unsigned nb = 0;
        int64_t reste = montant;
        for (uint32_t poche : {0x545AA73Au, 0x3CC9BCDCu, 0x96F2DE61u}) {
            if (reste <= 0) break;
            const int64_t dispo = appeler<int64_t>(kSommePoche, inv, kArgent, poche);
            const void* fiche = appeler<const void*>(kFichePoche, poche);
            if (dispo <= 0 || !fiche) continue;
            ListePiles liste;
            liste.piles = liste.place;
            const bool trouve = appeler<uint8_t>(kTrouverPiles, requete, kArgent, dispo < reste ? dispo : reste, &liste,
                                                 fiche, static_cast<void*>(nullptr)) != 0;
            for (uint32_t k = 0; trouve && liste.piles && k < liste.nb && nb < 32 && reste > 0; k++) {
                const Pile& p = liste.piles[k];
                if (!p.id || !p.cle[0] || !p.cle[1] || !p.instance[0] || !p.instance[1] || p.montant <= 0) continue;
                Retrait& r = retraits[nb++];
                r.raison = kRaisonRetrait;
                r.objet = kArgent;
                r.instance[0] = p.instance[0];
                r.instance[1] = p.instance[1];
                r.montant = p.montant < reste ? p.montant : reste;
                reste -= r.montant;
            }
            if (liste.piles && liste.piles != liste.place) appeler<void>(kLiberer, liste.piles);
        }
        if (reste > 0) return 5;

        const uint32_t aucune = *reinterpret_cast<const uint32_t*>(g_jeu + 0xAB3CD80);
        uint32_t id = aucune;
        uint64_t tx = appeler<uint64_t>(kNouvelleTransaction, requete, kRaisonRetrait, 0u, 0u);
        if (tx < 0x10000) return 6;
        for (unsigned i = 0; i < nb; i++) {
            if (appeler<uint8_t>(kAjouterRetrait, tx, &retraits[i], 0u)) continue;
            // Refusé : abandon puis destruction, comme le jeu quand il renonce (+0xDAABE4).
            void* const* vt = *reinterpret_cast<void* const* const*>(tx);
            reinterpret_cast<void (*)(uint64_t)>(vt[9])(tx);
            reinterpret_cast<void (*)(uint64_t, uint32_t)>(vt[3])(tx, 1u);
            return 7;
        }
        appeler<void>(kValider, requete, &id, &tx);
        return id == aucune ? 8 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        moteurPerdu();
        return 9;
    }
}

int trouverLocation(Vehicle v) {
    for (unsigned i = 0; i < g_loc.nb; i++)
        if (g_loc.connues[i] == v) return static_cast<int>(i);
    return -1;
}

void oublierLocation(int i) { g_loc.connues[i] = g_loc.connues[--g_loc.nb]; }

// Locations volées : leur action « Louer » reste coupée tant qu'elles existent (voir invite.h).
struct Prises {
    Vehicle voitures[16]{};
    unsigned nb = 0;
    int coupees[32] = {};
    int nbCoupees = 0;
    ULONGLONG prochaine = 0;
} g_prises;

void retenirPrise(Vehicle v) {
    for (unsigned i = 0; i < g_prises.nb; i++)
        if (g_prises.voitures[i] == v) return;
    if (g_prises.nb == 16) g_prises.voitures[0] = g_prises.voitures[--g_prises.nb];
    g_prises.voitures[g_prises.nb++] = v;
    g_prises.prochaine = 0;
}

void leverLocation(Ped ped, Vehicle v) {
    if (!(vh::invoke<Entity>(0x8F49AC9944BF22DDull, v, -1) == ped)) return;     // pas au volant
    const bool enregistree = estEnregistree(v);
    const bool reserve = estReserve(v) || (enregistree && aEtiquette(v, kEtiquetteMilitaire));
    suivreReserve(v, reserve);
    const bool volee = reserve || (enregistree && aEtiquette(v, kEtiquetteRefusee)) || v == g_loc.volee || trouverLocation(v) >= 0 || vh::invoke<bool>(0x14E9193CDDCCA2CFull, v);  // IS_VEHICLE_STOLEN
    uint32_t refus[8];
    AcquireSRWLockExclusive(&g_enq.verrou);
    if (volee) memcpy(g_enq.acceptee, &v, sizeof g_enq.acceptee);
    else g_enq.acceptee[0] = g_enq.acceptee[1] = 0;
    g_enq.reserve = reserve;
    const unsigned nbRefus = g_enq.nbRefus;
    memcpy(refus, g_enq.refus, sizeof refus);
    ReleaseSRWLockExclusive(&g_enq.verrou);
    if (nbRefus > g_loc.refusNotes) {
        noterLocation("refus du garage levé sur cette voiture volée (%lld étiquettes demandées)", nbRefus);
        for (unsigned i = g_loc.refusNotes; i < nbRefus; i++) noterLocation("  étiquette %08llX", refus[i]);
        g_loc.refusNotes = nbRefus;
    }
    if (!vh::invoke<bool>(0xCB9B2320262E3240ull, v, kMarqueLocation)) return;   // DECOR_EXIST_ON
    if (!vh::invoke<bool>(0x8E544E68210C0E4Full, v, kMarqueLocation)) return;   // DECOR_GET_BOOL
    if (!volee) return;                                                         // une vraie location reste refusée
    vh::invoke<bool>(0x85F775E2D4580A78ull, v, kMarqueLocation);                // DECOR_REMOVE
    if (vh::invoke<bool>(0xCB9B2320262E3240ull, v, kMarqueLocation))
        vh::invoke<bool>(0x64E3C88D01D91B9Full, v, kMarqueLocation, FALSE);     // DECOR_SET_BOOL
    retenirPrise(v);
    if (trouverLocation(v) < 0) {
        if (g_loc.nb == 16) oublierLocation(0);
        g_loc.connues[g_loc.nb++] = v;
    }
    noterLocation("location volée : le garage peut maintenant l'enregistrer");
    noterLocation("solde lu : %lld (natives : %lld)", soldeMoteur(), soldeNatives(ped));
}

// À chaque image.
void suivreLocations(Ped ped, Vehicle actuel, ULONGLONG t) {
    if (actuel.valid() && t >= g_loc.prochaine) {
        g_loc.prochaine = t + 250;
        leverLocation(ped, actuel);
    }
    suivreReserves(actuel, t);
    // Lu à chaque image, même si rien n'est dû : un ancien enregistrement ne doit pas compter plus tard.
    Vehicle v{};
    AcquireSRWLockExclusive(&g_enq.verrou);
    memcpy(&v, g_enq.enregistree, sizeof g_enq.enregistree);
    g_enq.enregistree[0] = g_enq.enregistree[1] = 0;
    ReleaseSRWLockExclusive(&g_enq.verrou);
    if (v.valid()) voitureEnregistree(v, t);
    suivreTraceur(t);
    if (!g_loc.nb && !g_loc.debut && !g_loc.controle) return;

    if (t >= g_loc.prochainSolde) {
        g_loc.prochainSolde = t + 250;
        const int64_t s = solde(ped);
        if (s >= 0) {
            if (g_loc.controle && (s <= g_loc.attendu || t >= g_loc.controle)) {
                noterLocation(s <= g_loc.attendu ? "supplément prélevé : solde %lld, attendu %lld"
                                                 : "supplément NON prélevé : solde %lld, attendu %lld", s, g_loc.attendu);
                g_loc.controle = 0;
            }
            if (g_loc.debut && t >= g_loc.debut + 3000) {
                const int64_t paye = g_loc.avant - s;
                if (paye > 0) {
                    g_loc.debut = 0;  // avant le retrait : jamais prélevé deux fois
                    int64_t sup = paye * g_regl.supplement / 100;
                    if (sup > s) sup = s;
                    const int etape = sup > 0 ? depenser(sup) : 0;
                    noterLocation("location enregistrée : payé %lld, supplément %lld", paye, sup);
                    if (etape) noterLocation("retrait impossible, étape %lld", etape);
                    else g_loc.attendu = s - sup, g_loc.controle = t + 10000;
                } else if (t >= g_loc.debut + 10000) {
                    g_loc.debut = 0;
                    noterLocation("location enregistrée : aucun paiement vu, pas de supplément");
                }
            }
            if (!g_loc.debut) g_loc.quand[g_loc.nbSoldes % 24] = t, g_loc.soldes[g_loc.nbSoldes++ % 24] = s;
        } else if ((g_loc.debut && t >= g_loc.debut + 10000) || (g_loc.controle && t >= g_loc.controle)) {
            g_loc.debut = g_loc.controle = 0;
            noterLocation("solde illisible : supplément abandonné");
        }
    }

    const int i = v.valid() ? trouverLocation(v) : -1;
    if (i >= 0 && !g_loc.debut) {
        oublierLocation(i);
        // Le prix peut être débité juste avant la validation : on part du solde le plus haut des 6 dernières secondes.
        g_loc.avant = -1;
        const unsigned n = g_loc.nbSoldes < 24 ? g_loc.nbSoldes : 24;
        for (unsigned k = 0; k < n; k++)
            if (t - g_loc.quand[k] <= 6000 && g_loc.soldes[k] > g_loc.avant) g_loc.avant = g_loc.soldes[k];
        g_loc.debut = t;
        noterLocation("le garage enregistre la location, solde avant : %lld", g_loc.avant);
    }
}
