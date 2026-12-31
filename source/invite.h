// Sur une location, « maintenir Y » (louer) prend la touche de « appuyer sur Y » (cloner la clé).
// Louer est une interaction posée par un script. Tant que le joueur vise cette voiture pour la voler, on suspend
// les interactions de scripts, puis on les rétablit. Cloner la clé vient du moteur, pas d'un script : ça reste.
// Inclus par vol_pay_n_spray.cpp après location.h, dans son namespace.
constexpr Fonction kInteraction{0x9E4C30, 0x7936E820EC834856ull}, kRessource{0x8BC570, 0x3D7202F88301418Dull},
    kSuspendre{0x20F4AA0, 0x8F0187E828EC8348ull};
constexpr float kPresInvite = 12.0f;
constexpr uint8_t kSuspendue = 0x20;  // à +0x8C dans l'interaction

struct Interactions {
    Vehicle voiture{};
    bool location = false, note = false;
    int coupees[256] = {};
    int nb = 0, remises = 0;
    ULONGLONG prochaine = 0;
} g_inv;

uint8_t* interactionDe(int id) { return appeler<uint8_t*>(kInteraction, id); }

// L'interaction a-t-elle une invite « à maintenir » ? (pour le journal)
bool aMaintenir(const uint8_t* p) {
    const uint8_t* invite = *reinterpret_cast<uint8_t* const*>(p + 0x1F0);
    if (!invite) return false;
    void* mode = *reinterpret_cast<void* const*>(invite + 0xC40);
    if (!mode) return false;
    return (**reinterpret_cast<uint8_t (***)(void*, uint32_t)>(mode))(mode, 0xD4472091) & 1;
}

// Interactions pas encore suspendues. Table des ressources des scripts : numéro = position << 8 | génération.
int chercherInteractions(int* sortie, int max, int* maintenir) {
    *maintenir = 0;
    __try {
        for (const Fonction* f : {&kInteraction, &kRessource, &kSuspendre})
            if (*reinterpret_cast<const uint64_t*>(g_jeu + f->rva) != f->octets) return -1;
        const uint8_t* table = *reinterpret_cast<uint8_t* const*>(g_jeu + 0x98F84A0);
        if (!table) return -1;
        const uint32_t capacite = *reinterpret_cast<const uint32_t*>(table + 0x0C);
        const uint32_t* etats = *reinterpret_cast<const uint32_t* const*>(table + 0x28);
        const uint32_t masque = *reinterpret_cast<const uint32_t*>(table + 0x30);
        if (!etats || !capacite || capacite > 100000) return -1;
        int n = 0;
        for (uint32_t i = 0; i < capacite && n < max; i++) {
            if ((etats[i] & masque) != masque) continue;
            const int id = static_cast<int>(i << 8 | (etats[i] >> 24 & 0x7F));
            const uint8_t* p = interactionDe(id);
            if (!p || (p[0x8C] & kSuspendue)) continue;  // déjà suspendue par le jeu : on n'y touche pas
            *maintenir += aMaintenir(p);
            sortie[n++] = id;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;  // facultatif : le reste du mod continue
    }
}

// 1 suspendue, 0 active, -1 disparue.
int etatInteraction(int id) {
    __try {
        const uint8_t* p = interactionDe(id);
        return p ? (p[0x8C] & kSuspendue) != 0 : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void suspendre(int id) { vh::invoke<void>(0x5960D85E51D7D4E1ull, id); }  // _INHIBIT_INTERACTION
void reprendre(int id) { vh::invoke<void>(0x9D6986B2C94D16FDull, id); }  // _INCLUDE_INTERACTION

void retablirInteractions() {
    for (int i = 0; i < g_inv.nb; i++)
        if (g_jeu && etatInteraction(g_inv.coupees[i]) == 1) reprendre(g_inv.coupees[i]);
    g_inv.nb = 0;
}

// Le véhicule auquel une interaction est attachée : son numéro dans le moteur.
constexpr size_t kVehiculeLie = 0x58;

// Interactions encore actives attachées à cette voiture.
int chercherLiees(Vehicle v, int* sortie, int max) {
    int ids[256], maintenir = 0;
    const int n = chercherInteractions(ids, 256, &maintenir);
    int nb = 0;
    __try {
        const uint8_t* veh = appeler<uint8_t*>(kVehicule, &v);
        if (!veh) return 0;
        const uint32_t numero = *reinterpret_cast<const uint32_t*>(veh + 0x9C);
        for (int i = 0; i < n && nb < max; i++) {
            const uint8_t* p = interactionDe(ids[i]);
            if (numero && p && *reinterpret_cast<const uint32_t*>(p + kVehiculeLie) == numero) sortie[nb++] = ids[i];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nb;
}

// Une location volée, enregistrée ou non, n'est plus à louer : sinon « maintenir Y » (louer) prend la touche
// de « monter », et le joueur ne peut plus remonter dans sa voiture.
void suivrePrises(Ped ped, Vehicle actuel, ULONGLONG t) {
    if (!g_prises.nb || !g_jeu || t < g_prises.prochaine) return;
    g_prises.prochaine = t + 200;
    const bool enVol = enTrainDeVoler(ped);
    for (unsigned i = 0; i < g_prises.nb;) {
        const Vehicle v = g_prises.voitures[i];
        if (!existe(v)) {
            g_prises.voitures[i] = g_prises.voitures[--g_prises.nb];
            continue;
        }
        i++;
        if (distance(ped, v) > kAbandon) continue;
        int ids[8];
        const int n = chercherLiees(v, ids, 8);
        for (int k = 0; k < n; k++) {
            suspendre(ids[k]);
            bool connue = false;
            for (int j = 0; j < g_prises.nbCoupees; j++) connue |= g_prises.coupees[j] == ids[k];
            if (connue) continue;
            if (g_prises.nbCoupees == 32) g_prises.coupees[0] = g_prises.coupees[--g_prises.nbCoupees];
            g_prises.coupees[g_prises.nbCoupees++] = ids[k];
            noterLocation("location volée : « Louer » coupé sur cette voiture (action %lld)", ids[k]);
        }
        if (actuel.valid() || enVol || distance(ped, v) > kDistance) continue;
        // Le script de location peut aussi interdire la voiture au joueur.
        vh::invoke<void>(0x93A7DA1AAB7FF2C7ull, v, TRUE);     // SET_VEHICLE_IS_CONSIDERED_BY_PLAYER
        if (vh::invoke<bool>(0xD77E69A98E3441C5ull, 0, v)) {  // interaction bloquée pour le joueur ?
            vh::invoke<void>(0xB75562FC1AFDD722ull, 0, v, FALSE);
            noterLocation("location volée : interdiction de monter levée");
        }
        const int etat = verrou(v);
        if (reserve(etat)) {
            poserVerrou(v, kOuvert);
            noterLocation("location volée : verrou %lld remis par le jeu, rouvert", etat);
        }
    }
}

// Mod déchargé (Insert) : les natives ne sont plus utilisables, on retire directement la marque.
void libererInteractions() {
    __try {
        for (int i = 0; g_jeu && i < g_inv.nb; i++)
            if (uint8_t* p = interactionDe(g_inv.coupees[i])) p[0x8C] &= static_cast<uint8_t>(~kSuspendue);
        for (int i = 0; g_jeu && i < g_prises.nbCoupees; i++)
            if (uint8_t* p = interactionDe(g_prises.coupees[i])) p[0x8C] &= static_cast<uint8_t>(~kSuspendue);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_inv.nb = 0;
    g_prises.nbCoupees = 0;
}

// À chaque image. cible : la voiture visée avec J, ou rien.
void suivreInteractions(Ped ped, Vehicle cible, ULONGLONG t) {
    if (cible != g_inv.voiture) {
        retablirInteractions();
        g_inv = {};
        g_inv.voiture = cible;
        g_inv.location = cible.valid() && existe(cible) && vh::invoke<bool>(0xCB9B2320262E3240ull, cible, kMarqueLocation) &&
                         vh::invoke<bool>(0x8E544E68210C0E4Full, cible, kMarqueLocation);
    }
    if (!g_inv.location || !g_jeu || !existe(cible)) return;
    if (distance(ped, cible) > kPresInvite) {
        retablirInteractions();
        return;
    }
    // Le script de location peut reprendre la sienne : on la suspend de nouveau aussitôt.
    for (int i = 0; i < g_inv.nb; i++) {
        if (etatInteraction(g_inv.coupees[i])) continue;
        suspendre(g_inv.coupees[i]);
        if (++g_inv.remises == 1) noterLocation("le jeu reprend une interaction : suspendue de nouveau");
    }
    if (t < g_inv.prochaine || enTrainDeVoler(ped)) return;
    g_inv.prochaine = t + 200;
    int ids[256], maintenir = 0;
    const int n = chercherInteractions(ids, 256 - g_inv.nb, &maintenir);
    for (int i = 0; i < n; i++) {
        suspendre(ids[i]);
        g_inv.coupees[g_inv.nb++] = ids[i];
    }
    if (n > 0) noterLocation("interactions suspendues près de la location : %lld, dont %lld à maintenir", n, maintenir);
    if (n <= 0 && !g_inv.nb && !g_inv.note) {
        g_inv.note = true;
        noterLocation(n < 0 ? "interactions illisibles" : "aucune interaction de script trouvée");
    }
}
