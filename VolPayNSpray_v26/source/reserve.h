// Véhicules de police et militaires : le garage peut les enregistrer.
// Le moteur a une seule fonction qui dit si un garage prend un véhicule, avec le motif de son refus. On ne change
// sa réponse que pour le véhicule de police ou militaire que le joueur conduit, et que pour les motifs liés au
// véhicule lui-même. Pour tous les autres, le jeu décide : traceurs avancés compris.
// Inclus par location.h, après noterLocation.
constexpr Fonction kRefusGarage{0x2B23220, 0x4C20EC8348535756ull};
constexpr uint32_t kTraceurMilitaire = 0x6CFDDD3E;       // joaat("MILITARY_TRACKER")
constexpr uint32_t kEmplacementTraceur = 0x8C570222;     // joaat("TRACKER")
constexpr int kClasseMilitaire = 19;                     // VC_MILITARY
// Motifs levés : 2 étiquette (police...), 4 modèle, 6 traceur avancé, 11 traceur militaire.
// Les autres (1, 8, 9 : service indisponible ; 10, 12, 14 : véhicule de mission...) restent au jeu.
constexpr uint32_t kMotifsLeves = 1u << 2 | 1u << 4 | 1u << 6 | 1u << 11;

uint32_t traceurDe(Vehicle v) { return vh::invoke<uint32_t>(0x5F92584040AFFA8Bull, v, kEmplacementTraceur); }

struct Reserves {
    Vehicle voiture{};               // véhicule de police ou militaire conduit
    uint8_t* fonction = nullptr;
    uint8_t* relais = nullptr;
    bool tentee = false;
    void* volatile objet = nullptr;  // le même, vu par le moteur
    volatile LONG enCours = 0, motifs = 0;
    uint32_t notes = 0;
    Vehicle parTraceur[16]{};        // reconnus à leur seul traceur militaire : il ne sera bientôt plus là
    unsigned nbParTraceur = 0;
    ULONGLONG prochainTraceur = 0;
    bool traceurNote = false;
} g_res;

bool estReserve(Vehicle v) {
    for (const Vehicle& c : g_res.parTraceur)
        if (c.valid() && c == v) return true;
    if (traceurDe(v) == kTraceurMilitaire) {
        g_res.parTraceur[g_res.nbParTraceur++ % 16] = v;
        return true;
    }
    return vh::invoke<bool>(0x1A222320871FDED3ull, v) ||                   // _IS_LAW_ENFORCEMENT_VEHICLE
           vh::invoke<int>(0xB9A1D69F41F0839Eull, v) == kClasseMilitaire;  // GET_VEHICLE_CLASS
}

// Après un redémarrage, un véhicule enregistré n'est plus « volé » et son traceur a disparu. Il garde pourtant
// l'étiquette que le garage refuse, y compris pour chaque catégorie de pièces : on le reconnaît à elle.
constexpr Fonction kDonnees{0x4DB6340, 0x3D003E000025C889ull}, kAEtiquette{0x1A2A90, 0x058B4820EC834856ull};
constexpr uint32_t kEtiquetteMilitaire = 0xD21F1E31;  // vue sur la Brigade et le Patriot
constexpr uint32_t kEtiquetteRefusee = 0xBBE92A6F;    // vue sur la Carbonizzare
constexpr int kMarqueEnregistree = 0x5C88851;

bool aEtiquette(Vehicle v, uint32_t etiquette) {
    if (!g_jeu) return false;
    __try {
        for (const Fonction* f : {&kDonnees, &kAEtiquette})
            if (*reinterpret_cast<const uint64_t*>(g_jeu + f->rva) != f->octets) return false;
        const uint8_t* veh = appeler<uint8_t*>(kVehicule, &v);
        if (!veh) return false;
        uint8_t* donnees = appeler<uint8_t*>(kDonnees, *reinterpret_cast<const uint32_t*>(veh + 0x9C));
        return donnees && (appeler<uint8_t>(kAEtiquette, donnees + 0x680, etiquette) & 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool estEnregistree(Vehicle v) {
    return vh::invoke<bool>(0xCB9B2320262E3240ull, v, kMarqueEnregistree) &&  // DECOR_EXIST_ON
           vh::invoke<bool>(0x8E544E68210C0E4Full, v, kMarqueEnregistree);    // DECOR_GET_BOOL
}

using RefusGarage = uint8_t (*)(uint32_t, void*, uint32_t, uint8_t*);

uint8_t refusGarage(uint32_t service, void* veh, uint32_t option, uint8_t* motif) {
    InterlockedIncrement(&g_res.enCours);
    uint8_t oui = reinterpret_cast<RefusGarage>(g_res.relais + 16)(service, veh, option, motif);  // le jeu répond d'abord
    if (!(oui & 1) && motif && veh && veh == g_res.objet && *motif < 32) {
        const uint32_t bit = 1u << *motif;
        InterlockedOr(&g_res.motifs, static_cast<LONG>(bit));
        if (bit & kMotifsLeves) {
            *motif = 0;
            oui = 1;
        }
    }
    InterlockedDecrement(&g_res.enCours);
    return oui;
}

bool poserRefusGarage() {
    if (g_res.tentee) return g_res.fonction != nullptr;
    g_res.tentee = true;
    uint8_t* f = g_jeu + kRefusGarage.rva;
    if (*reinterpret_cast<uint64_t*>(f) != kRefusGarage.octets) return false;
    uint8_t* r = allouerPres(g_jeu);
    if (!r) return false;
    const uint8_t saut[] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp [adresse qui suit]
    RefusGarage notre = refusGarage;
    uint8_t* suite = f + 7;
    memcpy(r, saut, 6);
    memcpy(r + 6, &notre, 8);
    memcpy(r + 16, f, 7);  // début d'origine : push rsi, rdi, rbx ; sub rsp, 0x20
    memcpy(r + 23, saut, 6);
    memcpy(r + 29, &suite, 8);
    g_res.relais = r;  // jamais libéré : un appel peut être en cours dedans
    const int32_t rel = static_cast<int32_t>(r - (f + 5));
    uint64_t octets = kRefusGarage.octets;
    uint8_t* o = reinterpret_cast<uint8_t*>(&octets);
    o[0] = 0xE9;
    memcpy(o + 1, &rel, 4);
    o[5] = o[6] = 0x90;
    if (!ecrireCode(f, octets)) return false;
    g_res.fonction = f;
    return true;
}

void retirerRefusGarage() {
    g_res.objet = nullptr;
    if (!g_res.fonction) return;
    int32_t rel;
    memcpy(&rel, g_res.fonction + 1, 4);
    if (g_res.fonction[0] == 0xE9 && g_res.fonction + 5 + rel == g_res.relais) ecrireCode(g_res.fonction, kRefusGarage.octets);
    g_res.fonction = nullptr;
    for (int i = 0; i < 100 && g_res.enCours; i++) Sleep(2);
    Sleep(5);
}

void suivreReserve(Vehicle v, bool reserve) {  // véhicule conduit
    if (!reserve) {
        g_res.voiture = {};
        return;
    }
    if (v == g_res.voiture) return;
    g_res.voiture = v;
    g_res.notes = 0;
    g_res.traceurNote = false;
    InterlockedExchange(&g_res.motifs, 0);
    const bool pret = g_jeu && poserRefusGarage();
    noterLocation(pret ? "véhicule de police ou militaire (classe %lld, traceur %08llX) : le garage peut l'enregistrer"
                       : "véhicule de police ou militaire (classe %lld, traceur %08llX) : fonction du garage non reconnue",
                  vh::invoke<int>(0xB9A1D69F41F0839Eull, v), traceurDe(v));
}

uint8_t* objetMoteur(Vehicle v) {
    __try {
        return appeler<uint8_t*>(kVehicule, &v);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Les scripts du garage refusent aussi le traceur par leurs propres moyens : on l'enlève vraiment
// dès que le garage examine le véhicule, c'est-à-dire devant sa porte et pas avant.
void retirerTraceurAuGarage(Vehicle v, ULONGLONG t) {
    if (t < g_res.prochainTraceur) return;
    AcquireSRWLockShared(&g_enq.verrou);
    const ULONGLONG question = g_enq.question;
    const bool lui = !memcmp(g_enq.voiture, &v, sizeof g_enq.voiture);
    ReleaseSRWLockShared(&g_enq.verrou);
    if (!lui || !question || t > question + 1500) return;
    g_res.prochainTraceur = t + 500;
    const uint32_t h = traceurDe(v);
    if (!h) return;
    vh::invoke<void>(0xBAF45734DD937C4Eull, v, h);  // _REMOVE_MOD_ITEM_FROM_VEHICLE
    if (!g_res.traceurNote) noterLocation("devant le garage : traceur %08llX retiré, reste %08llX", h, traceurDe(v));
    g_res.traceurNote = true;
}

// À chaque image. actuel : le véhicule conduit ; à pied, plus rien n'est accepté.
void suivreReserves(Vehicle actuel, ULONGLONG t) {
    if (actuel.valid() && actuel == g_res.voiture && existe(actuel)) retirerTraceurAuGarage(actuel, t);
    if (!g_res.fonction) return;
    const bool la = g_jeu && g_res.voiture.valid() && actuel == g_res.voiture && existe(actuel);
    g_res.objet = la ? objetMoteur(actuel) : nullptr;
    const uint32_t nouveaux = static_cast<uint32_t>(g_res.motifs) & ~g_res.notes;
    for (int i = 0; i < 32; i++)
        if (nouveaux >> i & 1) noterLocation(kMotifsLeves >> i & 1 ? "refus du garage levé, motif %lld" : "refus du garage laissé, motif %lld", i);
    g_res.notes |= nouveaux;
}
