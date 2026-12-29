// Après un vol au Pay'n'Spray, le garage bloque sur la voiture tant que le joueur n'est pas descendu puis
// remonté. On le lui fait croire : une seconde « à pied », pour son script seulement, sans toucher au joueur.
// Inclus par vol_pay_n_spray.cpp après location.h, dans son namespace.
struct Porte {
    Vehicle voiture{};
    bool fini = true;
    int essais = 0, notes = 0;
    ULONGLONG prochain = 0, fin = 0, prochainEtat = 0;
    uint32_t etat = 0xFFFFFFFF;
} g_porte;

// Note ce qui change sur la voiture volée, surtout quand le joueur descend et remonte.
void noterChangements(Vehicle v, bool dedans, ULONGLONG t) {
    if (!g_enq.active || t < g_porte.prochainEtat || g_porte.notes >= 40) return;
    g_porte.prochainEtat = t + 250;
    uint32_t e[24], prop = 0;
    const int n = lireEtiquettes(v, e, 24, &prop);
    const bool mission = vh::invoke<bool>(0xB24B442EEC7E6F09ull, v);  // IS_ENTITY_A_MISSION_ENTITY
    const uint32_t etat = (prop & 0xFFFF) | (mission ? 1u << 16 : 0) | (dedans ? 1u << 17 : 0) | (static_cast<uint32_t>(n & 31) << 18);
    if (etat == g_porte.etat) return;
    g_porte.etat = etat;
    g_porte.notes++;
    char l[160];
    std::snprintf(l, sizeof l, "voiture volée : dedans=%d propriété=%08X mission=%d étiquettes=%d", dedans, prop, mission, n);
    ecrireLigne(l);
}

void suivrePorte(Ped ped, Vehicle actuel, ULONGLONG t) {
    if (g_loc.volee != g_porte.voiture) {
        g_porte = {};
        g_porte.voiture = g_loc.volee;
        g_porte.fini = false;
        g_porte.prochain = t + 3000;
    }
    const Vehicle v = g_porte.voiture;
    if (!v.valid() || !g_enq.active) return;
    if (!existe(v)) {
        g_enq.aPied = false;
        g_porte = {};
        g_loc.volee = {};
        return;
    }
    const bool dedans = actuel == v;
    noterChangements(v, dedans, t);
    if (g_porte.fini) return;

    AcquireSRWLockExclusive(&g_enq.verrou);
    memcpy(g_enq.joueur, &ped, sizeof g_enq.joueur);
    const bool accepte = !memcmp(g_enq.examinee, &v, sizeof g_enq.examinee);
    const ULONGLONG question = g_enq.question;
    ReleaseSRWLockExclusive(&g_enq.verrou);
    if (accepte) {
        g_enq.aPied = false;
        g_porte.fini = true;
        noterLocation("le garage examine la voiture volée (%lld essais)", g_porte.essais);
        return;
    }
    if (g_enq.aPied) {
        if (!dedans || t >= g_porte.fin) {
            g_enq.aPied = false;
            g_porte.prochain = t + 3000;  // le temps qu'il refasse ses contrôles
        }
        return;
    }
    // Seulement au volant, et tant que le garage pose des questions sur cette voiture sans aller au bout.
    if (dedans && t >= g_porte.prochain && t - question < 1500 && g_porte.essais < 100) {
        if (!g_porte.essais++) noterLocation("le garage bloque sur la voiture volée : il est relancé");
        g_porte.fin = t + 1000;
        g_enq.aPied = true;
    }
}
