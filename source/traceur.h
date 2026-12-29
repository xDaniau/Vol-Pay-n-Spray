// Quand le garage enregistre un véhicule de police ou militaire, son traceur est retiré.
// Pour les autres voitures, le mod ne touche pas au traceur : c'est au jeu de le faire.
// Inclus par location.h, après noterLocation. Niveaux : d'après VISE (licence MIT).
constexpr uint32_t kTraceurs[] = {0x8BC8BE8D, 0x3A402C7E, 0xBCD8A25F, 0x2147F71C, 0x6CFDDD3E};  // du standard au militaire

struct Traceur {
    Vehicle voiture{};
    ULONGLONG prochaine = 0, fin = 0;
    bool note = false;
} g_trc;

void voitureEnregistree(Vehicle v, ULONGLONG t) {
    g_trc = {};
    if (!existe(v) || !estReserve(v)) return;
    g_trc.voiture = v;
    g_trc.fin = t + 8000;
}

// À chaque image. Dès l'enregistrement, puis contrôlé pendant 8 s au cas où le garage le remettrait.
void suivreTraceur(ULONGLONG t) {
    if (!g_trc.fin || t < g_trc.prochaine) return;
    g_trc.prochaine = t + 500;
    if (!existe(g_trc.voiture)) {
        noterLocation("traceur : la voiture enregistrée a disparu avant la fin du contrôle");
        g_trc = {};
        return;
    }
    const uint32_t avant = traceurDe(g_trc.voiture);
    bool connu = false;
    for (uint32_t h : kTraceurs) connu |= h == avant;
    if (connu) {
        vh::invoke<void>(0xBAF45734DD937C4Eull, g_trc.voiture, avant);  // _REMOVE_MOD_ITEM_FROM_VEHICLE
        if (!g_trc.note) noterLocation("voiture enregistrée : traceur %08llX, retrait demandé", avant);
        g_trc.note = true;
    }
    if (t < g_trc.fin) return;
    const uint32_t reste = traceurDe(g_trc.voiture);
    if (reste) noterLocation("traceur TOUJOURS là après l'enregistrement : %08llX", reste);
    else noterLocation(g_trc.note ? "traceur retiré" : "voiture enregistrée : elle n'avait pas ou plus de traceur");
    g_trc = {};
}
