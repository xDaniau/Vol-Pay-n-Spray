// Sous VISE : l'appli s'affiche dans le vrai écran du téléphone, comme celles du jeu.
// Le mod dessine dans un écran à lui, puis le jeu le montre sur le téléphone à la place du sien, rendu à la fermeture.
// Inclus par vise.h, dans le namespace du mod.
constexpr int kRgba8 = 28;             // DXGI_FORMAT_R8G8B8A8_UNORM
constexpr int kDessinsAvant = 3;       // le jeu affiche avec une ou deux images de retard
constexpr ULONGLONG kAvantLiberer = 500, kSansTelephone = 3000;

struct Vitre {
    Entity objet{};
    int ecran = 0, original = 0, dessins = 0;
    bool posee = false, note = false;
    ULONGLONG rendueA = 0, perdueA = 0;
} g_vitre;

// Plat, deux fois plus haut que large, de la taille d'une main.
bool formeDeTelephone(uint64_t modele) {
    alignas(16) Vector3 bas{}, haut{};  // le jeu y écrit 16 octets alignés
    vh::invoke<void>(0x2FAB58182347222Aull, modele, &bas, &haut);  // GET_MODEL_DIMENSIONS
    float d[3] = {haut.x - bas.x, haut.y - bas.y, haut.z - bas.z};
    std::sort(d, d + 3);
    return d[0] > 0.001f && d[0] < 0.04f && d[1] > 0.05f && d[1] < 0.13f && d[2] > 0.11f && d[2] < 0.24f && d[2] > d[1] * 1.5f;
}

// Jamais worldGetNear ici : sous VISE, il lit la position de tous les objets de la ville et l'un d'eux fait planter le jeu (v30).
Entity telephoneEnMain(Ped ped) {
    const uint64_t attendu = vh::invoke<uint64_t>(0xC9C4698B309482AEull, ped);  // _GET_MOBILE_PHONE_MODEL_FOR_PED
    for (const uint64_t main : {0x562E4C2A72A20A2Full, 0xECDA45FE2912BC38ull}) {  // _GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND, puis LEFT
        const Entity o = vh::invoke<Entity>(main, ped);
        if (!existe(o) || !vh::invoke<bool>(0x5C8A0210F5D85AB9ull, o)) continue;  // IS_ENTITY_AN_OBJECT
        const uint64_t modele = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, o);   // GET_ENTITY_MODEL
        if (modele && (modele == attendu || formeDeTelephone(modele))) return o;
    }
    return {};
}

int ecranDe(Entity objet) { return vh::invoke<int>(0x05DB53CE80F94EE6ull, objet, 0); }                            // _GET_ENTITY_RENDER_TARGET_ID
void montrerSur(Entity objet, int ecran) { vh::invoke<int>(0x8322B5196D98C143ull, objet, 0, ecran); }            // _UPDATE_RENDER_TARGET_ON_ENTITY
void dessinerDans(int ecran) { vh::invoke<void>(0xD72A98A81AAF321Eull, ecran); }                                  // SET_TEXT_RENDER_ID

// À chaque image tant que l'appli est fermée : l'écran du jeu revient d'abord, le nôtre n'est libéré qu'une fois plus affiché.
void rendreLaVitre(ULONGLONG t) {
    if (!g_vitre.ecran) return;
    if (!g_vitre.rendueA) g_vitre.rendueA = t;
    if (g_vitre.posee && existe(g_vitre.objet)) {
        montrerSur(g_vitre.objet, g_vitre.original);
        if (ecranDe(g_vitre.objet) == g_vitre.ecran) return;
        g_vitre.posee = false;
        g_vitre.rendueA = t;
        return;
    }
    if (t - g_vitre.rendueA < kAvantLiberer) return;
    vh::invoke<void>(0xB349B42239365CDFull, g_vitre.ecran);  // _DEALLOCATE_RENDER_TARGET
    const bool note = g_vitre.note;
    const ULONGLONG perdueA = g_vitre.perdueA;
    g_vitre = {};
    g_vitre.note = note;
    g_vitre.perdueA = perdueA;
}

// À chaque image tant que l'appli est ouverte. Faux si le téléphone n'a pas d'écran à nous donner.
bool dessinerSurLaVitre(Ped ped, ULONGLONG t, uint64_t cle, uint32_t nom, int largeur, int hauteur) {
    const Entity o = telephoneEnMain(ped);
    if (!o.valid() || (g_vitre.ecran && !(g_vitre.objet == o))) {
        rendreLaVitre(t);
        if (!g_vitre.perdueA) g_vitre.perdueA = t;
        return t - g_vitre.perdueA < kSansTelephone;
    }
    if (!g_vitre.ecran) {
        const int ecran = vh::invoke<int>(0x1C97BB4B57671734ull, largeur, hauteur, kRgba8, FALSE);  // _ALLOCATE_RENDER_TARGET
        if (ecran <= 0) return false;
        g_vitre.ecran = ecran;
        g_vitre.objet = o;
    }
    if (g_vitre.rendueA) {  // rouverte avant d'avoir été libérée
        g_vitre.rendueA = 0;
        g_vitre.dessins = 0;
    }
    if (g_vitre.dessins >= kDessinsAvant) {
        const int actuel = ecranDe(o);
        if (actuel > 0 && actuel != g_vitre.ecran) g_vitre.original = actuel;
        if (g_vitre.original <= 0) {
            if (!g_vitre.perdueA) g_vitre.perdueA = t;
            return t - g_vitre.perdueA < kSansTelephone;
        }
        if (actuel != g_vitre.ecran) montrerSur(o, g_vitre.ecran);
        g_vitre.posee = true;
        if (!g_vitre.note) noterLocation("vitre : écran %lld affiché à la place du %lld", g_vitre.ecran, g_vitre.original);
        g_vitre.note = true;
    }
    g_vitre.perdueA = 0;
    const int normal = vh::invoke<int>(0x92C93F43E72CA7D7ull);  // GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID
    dessinerDans(g_vitre.ecran);
    vh::invoke<void>(kDessinerImage, cle, nom, 0.5f, 0.5f, 1.0f, 1.0f, 0.0f, 255, 255, 255, 255, 0.0f, 0.0f, 1.0f, 1.0f);
    dessinerDans(normal);  // toujours : sinon le reste du jeu se dessinerait dans le téléphone
    g_vitre.dessins++;
    return true;
}
