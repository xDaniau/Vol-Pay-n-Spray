// Enquête : note ce que les scripts du jeu demandent sur la voiture du joueur, pour trouver la règle
// qui refuse d'enregistrer une location. Observation seule, sauf deux réponses :
// le garage ne voit pas les étiquettes qui lui font refuser une voiture volée,
// et il peut croire un instant que le joueur est à pied (porte.h).
// Inclus par vol_pay_n_spray.cpp, dans son namespace. Résultats dans mods\VolPayNSpray_enquete\.
#include "enquete_liste.h"

constexpr Fonction kFilCourant{0x4F61E80, 0x4830EC8348535756ull}, kFil{0x4F61F30, 0x75C98520EC834856ull},
    kEtiquettes{0x54B9F30, 0x158D4800000511B8ull}, kPropriete{0x4FC0920, 0x158D4800000511B8ull};
constexpr int kNbObservees = static_cast<int>(sizeof kObservees / sizeof kObservees[0]);
constexpr size_t kPlaceStub = 64;

struct Contexte {  // appel d'une native par un script
    uint64_t* args;
    uint64_t* retour;
    int32_t nbArgs;
};
struct Releve {
    uint64_t args[5], retour;
    uint32_t script;
    uint8_t native, nbArgs;
};

struct Enquete {
    bool tentee = false, active = false;
    uint8_t* stubs = nullptr;
    uint64_t origine[kNbObservees] = {};
    bool posee[kNbObservees] = {};
    volatile LONG enCours = 0;
    SRWLOCK verrou = SRWLOCK_INIT;
    // Protégé par verrou :
    uint64_t voiture[2] = {};
    uint64_t enregistree[2] = {};  // voiture que le garage vient d'enregistrer (lu par location.h)
    uint64_t acceptee[2] = {};     // voiture volée que le garage doit accepter (écrit par location.h)
    uint32_t refus[8] = {};        // étiquettes demandées par le garage au moment du refus levé
    unsigned nbRefus = 0;
    uint64_t joueur[2] = {};       // le personnage, écrit par porte.h
    uint64_t examinee[2] = {};     // dernière voiture dont le garage a passé les premiers contrôles
    bool reserve = false;          // acceptee est un véhicule de police ou militaire (écrit par location.h)
    ULONGLONG question = 0;        // dernière question du garage sur la voiture volée
    volatile bool aPied = false;   // le garage doit croire le joueur descendu
    uint32_t modele[2] = {};  // le modèle, puis sa fiche d'objet quand un script la demande
    Releve file[512];
    unsigned nbFile = 0, perdus = 0;
    uint64_t vus[4096] = {};
    unsigned nbVus = 0;
    // Fil du mod seulement :
    uint32_t copies[64] = {};
    unsigned nbCopies = 0;
    char dossier[MAX_PATH] = {};
} g_enq;

uint8_t* filDuScript() {
    uint32_t id = 0;
    appeler<void*>(kFilCourant, &id);
    return id ? appeler<uint8_t*>(kFil, id) : nullptr;
}

// Script dont le fil exécute l'appel (0 : hors script).
uint32_t scriptCourant() {
    __try {
        const uint8_t* fil = filDuScript();
        return fil ? *reinterpret_cast<const uint32_t*>(fil + 0x2B8) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool dejaVu(const Releve& r) {
    uint64_t h = 1469598103934665603ull;
    auto mele = [&h](uint64_t x) { h = (h ^ x) * 1099511628211ull; h ^= h >> 29; };
    mele(r.script);
    mele(r.native);
    for (int i = 0; i < r.nbArgs; i++) mele(r.args[i]);
    mele(r.retour);
    if (!h) h = 1;
    if (g_enq.nbVus > 3500) return true;  // plein : on n'écrit plus rien pour cette voiture
    for (size_t i = h & 4095;; i = (i + 1) & 4095) {
        if (g_enq.vus[i] == h) return true;
        if (!g_enq.vus[i]) {
            g_enq.vus[i] = h;
            g_enq.nbVus++;
            return false;
        }
    }
}

// Liste d'étiquettes d'un script : nombre en +8, pas en +0x10, première étiquette en +0x28.
unsigned lireListe(uint64_t adresse, uint32_t* sortie, unsigned max) {
    __try {
        const uint8_t* l = reinterpret_cast<const uint8_t*>(adresse);
        const uint32_t nb = *reinterpret_cast<const uint32_t*>(l + 8), pas = *reinterpret_cast<const uint32_t*>(l + 0x10);
        unsigned n = 0;
        for (; n < nb && n < max; n++) sortie[n] = *reinterpret_cast<const uint32_t*>(l + 0x28 + size_t{n} * pas);
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void observer(Contexte* c, uint32_t n) {
    InterlockedIncrement(&g_enq.enCours);
    Releve r{};
    const bool vrai = c->nbArgs >= 0;  // négatif : le jeu demande seulement l'identifiant de la native
    if (vrai && c->args) {
        r.nbArgs = static_cast<uint8_t>(c->nbArgs > 5 ? 5 : c->nbArgs);
        memcpy(r.args, c->args, r.nbArgs * 8u);
    }
    uint64_t* const retour = c->retour;
    reinterpret_cast<void (*)(Contexte*)>(g_enq.stubs + n * kPlaceStub + 32)(c);  // le jeu répond d'abord
    // Le garage marque la voiture qu'il enregistre : DECOR_SET_BOOL(voiture, 0x05C88851, vrai).
    if (vrai && r.nbArgs == 4 && kObservees[n].rva == 0x3CDA1B0 && static_cast<uint32_t>(r.args[2]) == 0x5C88851 &&
        static_cast<uint32_t>(r.args[3]) && scriptCourant() == 0x9866AF61) {
        AcquireSRWLockExclusive(&g_enq.verrou);
        memcpy(g_enq.enregistree, r.args, sizeof g_enq.enregistree);
        ReleaseSRWLockExclusive(&g_enq.verrou);
    }
    if (vrai && r.nbArgs) {
        AcquireSRWLockShared(&g_enq.verrou);
        const bool concerne = kObservees[n].entite
                                  ? r.nbArgs >= 2 && g_enq.voiture[0] && r.args[0] == g_enq.voiture[0] && r.args[1] == g_enq.voiture[1]
                                  : g_enq.modele[0] && r.args[0] && (static_cast<uint32_t>(r.args[0]) == g_enq.modele[0] ||
                                                          static_cast<uint32_t>(r.args[0]) == g_enq.modele[1]);
        ReleaseSRWLockShared(&g_enq.verrou);
        if (concerne) {
            if (retour) r.retour = *retour;
            r.native = static_cast<uint8_t>(n);
            r.script = scriptCourant();
            AcquireSRWLockExclusive(&g_enq.verrou);
            if (kObservees[n].rva == 0x4A829C0) g_enq.modele[1] = static_cast<uint32_t>(r.retour);  // _GET_CURRENT_VEHICLE_ITEM
            if (!dejaVu(r)) {
                if (g_enq.nbFile < 512) g_enq.file[g_enq.nbFile++] = r;
                else g_enq.perdus++;
            }
            ReleaseSRWLockExclusive(&g_enq.verrou);
        }
    }
    // _DOES_VEHICLE_HAVE_ANY_TAG : les voitures que le garage accepte répondent non à toutes ses questions.
    // Le script principal pose les mêmes : même réponse, mais seulement pour un véhicule de police ou militaire
    // et pour des étiquettes que le garage a déjà refusées.
    if (vrai && r.nbArgs == 3 && kObservees[n].rva == 0x4A80E20 && retour && *retour) {
        const uint32_t script = scriptCourant();
        if (script == 0x9866AF61 || script == 0x5B5EEFFE) {
            uint32_t liste[8];
            const unsigned nb = lireListe(r.args[2], liste, 8);
            AcquireSRWLockExclusive(&g_enq.verrou);
            bool non = g_enq.acceptee[0] && r.args[0] == g_enq.acceptee[0] && r.args[1] == g_enq.acceptee[1];
            if (non && script == 0x5B5EEFFE) non = g_enq.reserve && nb && nb < 8;
            for (unsigned i = 0; non && i < nb; i++) {
                unsigned k = 0;
                while (k < g_enq.nbRefus && g_enq.refus[k] != liste[i]) k++;
                if (k < g_enq.nbRefus) continue;
                if (script == 0x5B5EEFFE) non = false;
                else if (g_enq.nbRefus < 8) g_enq.refus[g_enq.nbRefus++] = liste[i];
            }
            ReleaseSRWLockExclusive(&g_enq.verrou);
            if (non) *retour = 0;
        }
    }
    if (vrai && r.nbArgs == 3 && scriptCourant() == 0x9866AF61) {
        const bool texte = kObservees[n].rva == 0x3CDA4F0 && static_cast<uint32_t>(r.args[2]) == 0x368AC64;
        const bool etiquettes = kObservees[n].rva == 0x4A80E20;
        if (texte || etiquettes) {
            AcquireSRWLockExclusive(&g_enq.verrou);
            if (texte) memcpy(g_enq.examinee, r.args, sizeof g_enq.examinee);
            else if (g_enq.voiture[0] && r.args[0] == g_enq.voiture[0] && r.args[1] == g_enq.voiture[1]) g_enq.question = GetTickCount64();
            ReleaseSRWLockExclusive(&g_enq.verrou);
        }
    }
    InterlockedDecrement(&g_enq.enCours);
}

// Questions du garage sur le joueur.
void observerJoueur(Contexte* c, uint32_t n) {
    InterlockedIncrement(&g_enq.enCours);
    const Observee& o = kObservees[n];
    Releve r{};
    const bool vrai = c->nbArgs >= 0;
    if (vrai && c->args) {
        r.nbArgs = static_cast<uint8_t>(c->nbArgs > 5 ? 5 : c->nbArgs);
        memcpy(r.args, c->args, r.nbArgs * 8u);
    }
    uint64_t* const retour = c->retour;
    reinterpret_cast<void (*)(Contexte*)>(g_enq.stubs + n * kPlaceStub + 32)(c);
    if (vrai && retour && scriptCourant() == 0x9866AF61) {
        r.retour = *retour;
        r.native = static_cast<uint8_t>(n);
        r.script = 0x9866AF61;
        AcquireSRWLockExclusive(&g_enq.verrou);
        const uint64_t* sujet = o.joueur == 3 ? g_enq.voiture : g_enq.joueur;
        const bool lui = r.nbArgs >= 2 && sujet[0] && r.args[0] == sujet[0] && r.args[1] == sujet[1];
        if (g_enq.voiture[0] && (lui || o.joueur == 4) && !dejaVu(r)) {
            if (g_enq.nbFile < 512) g_enq.file[g_enq.nbFile++] = r;
            else g_enq.perdus++;
        }
        // Au volant : seulement si c'est bien le joueur qui y est.
        const bool cache = g_enq.aPied && lui && o.joueur != 4 &&
                           (o.joueur != 3 || (retour[0] == g_enq.joueur[0] && retour[1] == g_enq.joueur[1]));
        ReleaseSRWLockExclusive(&g_enq.verrou);
        if (cache) {
            retour[0] = 0;
            if (o.joueur != 2) retour[1] = 0;  // une entité tient sur deux cases
        }
    }
    InterlockedDecrement(&g_enq.enCours);
}

// Premiers octets attendus d'une native, et combien le stub en recopie (instructions entières).
int debutAttendu(const Observee& o, uint8_t* d) {
    const uint8_t normal[10] = {0x56, 0x57, 0x48, 0x83, 0xEC, o.cadre, 0x83, 0x79, 0x10, 0x00};
    const uint8_t avecRbx[10] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, o.cadre, 0x83, 0x79, 0x10};
    const uint8_t longue[10] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83};
    memcpy(d, o.forme == 0 ? normal : o.forme == 1 ? avecRbx : longue, 10);
    return o.forme == 1 ? 7 : 6;
}

void ecrireFichier(const char* nom, const void* donnees, size_t taille, bool ajouter) {
    char chemin[MAX_PATH + 40];
    std::snprintf(chemin, sizeof chemin, "%s\\%s", g_enq.dossier, nom);
    HANDLE f = CreateFileA(chemin, ajouter ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           ajouter ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD ecrit;
    WriteFile(f, donnees, static_cast<DWORD>(taille), &ecrit, nullptr);
    CloseHandle(f);
}

void ecrireLigne(const char* texte) {
    char ligne[600];
    SYSTEMTIME h;
    GetLocalTime(&h);
    const int n = std::snprintf(ligne, sizeof ligne, "[%02d:%02d:%02d] %s\r\n", h.wHour, h.wMinute, h.wSecond, texte);
    ecrireFichier("enquete.txt", ligne, n < static_cast<int>(sizeof ligne) ? n : sizeof ligne - 1, true);
}

// Saut de 5 octets au début de chaque native observée, vérifiée octet par octet avant.
void poserEnquete() {
    if (g_enq.tentee || !g_jeu) return;
    g_enq.tentee = true;
    char local[MAX_PATH];
    const DWORD l = GetEnvironmentVariableA("LOCALAPPDATA", local, sizeof local);
    if (!l || l > 180) return;
    std::snprintf(g_enq.dossier, sizeof g_enq.dossier, "%s\\VIctorySuspect\\mods\\VolPayNSpray_enquete", local);
    CreateDirectoryA(g_enq.dossier, nullptr);
    for (const Fonction* f : {&kFilCourant, &kFil, &kEtiquettes, &kPropriete})
        if (*reinterpret_cast<uint64_t*>(g_jeu + f->rva) != f->octets) return;
    g_enq.stubs = allouerPres(g_jeu, kNbObservees * kPlaceStub);
    if (!g_enq.stubs) return;
    int n = 0;
    for (int i = 0; i < kNbObservees; i++) {
        uint8_t* f = g_jeu + kObservees[i].rva;
        uint8_t attendu[10];
        const int copie = debutAttendu(kObservees[i], attendu);
        if (memcmp(f, attendu, sizeof attendu)) continue;  // autre mod déjà passé, ou autre version
        uint8_t* s = g_enq.stubs + i * kPlaceStub;
        void (*cible)(Contexte*, uint32_t) = kObservees[i].joueur ? observerJoueur : observer;
        const uint8_t entree[] = {0xBA, static_cast<uint8_t>(i), 0, 0, 0, 0xFF, 0x25, 0, 0, 0, 0};  // mov edx, i ; jmp [suivant]
        memcpy(s, entree, sizeof entree);
        memcpy(s + sizeof entree, &cible, 8);
        const uint8_t saut[] = {0xFF, 0x25, 0, 0, 0, 0};
        uint8_t* suite = f + copie;
        memcpy(s + 32, attendu, copie);  // début d'origine, puis la suite de la native
        memcpy(s + 32 + copie, saut, sizeof saut);
        memcpy(s + 38 + copie, &suite, 8);
        uint64_t octets;
        memcpy(&octets, f, 8);
        g_enq.origine[i] = octets;
        uint8_t* o = reinterpret_cast<uint8_t*>(&octets);
        const int32_t rel = static_cast<int32_t>(s - (f + 5));
        o[0] = 0xE9;
        memcpy(o + 1, &rel, 4);
        o[5] = 0x90;
        g_enq.posee[i] = ecrireCode(f, octets);
        n += g_enq.posee[i];
    }
    g_enq.active = n > 0;
    char t[120];
    std::snprintf(t, sizeof t, "[Vol Pay'n'Spray] enquête : %d fonctions observées sur %d", n, kNbObservees);
    logLine(t);
}

void retirerEnquete() {
    for (int i = 0; i < kNbObservees; i++) {
        if (!g_enq.posee[i]) continue;
        uint8_t* f = g_jeu_code + kObservees[i].rva;
        int32_t rel;
        memcpy(&rel, f + 1, 4);
        if (f[0] == 0xE9 && f + 5 + rel == g_enq.stubs + i * kPlaceStub) ecrireCode(f, g_enq.origine[i]);
        g_enq.posee[i] = false;
    }
    // Les stubs ne sont jamais libérés ; on laisse sortir un appel encore en cours dans ce module.
    for (int i = 0; i < 100 && g_enq.enCours; i++) Sleep(2);
    if (g_enq.active) Sleep(5);
    g_enq.active = false;
}

// Étiquettes de la voiture : table du jeu par groupes de 16 (16 octets de contrôle, puis 16 cases de 8 octets).
int lireEtiquettes(Vehicle v, uint32_t* sortie, int max, uint32_t* propriete) {
    int n = 0;
    __try {
        const uint8_t* veh = appeler<uint8_t*>(kVehicule, &v);
        if (!veh) return -1;
        const uint32_t id = *reinterpret_cast<const uint32_t*>(veh + 0x9C);
        const uint8_t* p = appeler<uint8_t*>(kPropriete, id);
        *propriete = p ? *reinterpret_cast<const uint32_t*>(p + 0xE0) : 0;
        const uint8_t* c = appeler<uint8_t*>(kEtiquettes, id);
        if (!c) return 0;
        const uint32_t groupes = *reinterpret_cast<const uint32_t*>(c + 0x20);
        const uint8_t* table = *reinterpret_cast<uint8_t* const*>(c + 0x30);
        if (!table || groupes > 64) return 0;
        for (uint32_t g = 0; g < groupes; g++, table += 0x90)
            for (int i = 0; i < 16; i++)
                if (!(table[i] & 0x80) && n < max) sortie[n++] = *reinterpret_cast<const uint32_t*>(table + 16 + i * 8);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

void noterVoiture(const char* quand, Vehicle v) {
    uint32_t e[24], prop = 0;
    const int n = lireEtiquettes(v, e, 24, &prop);
    char t[500];
    int k = std::snprintf(t, sizeof t, "%s : propriété=%08X étiquettes(%d)=", quand, prop, n);
    for (int i = 0; i < n; i++) k += std::snprintf(t + k, sizeof t - k, " %08X", e[i]);
    ecrireLigne(t);
}

// Copie du script tel qu'il est en mémoire (lecture seule), pour lire sa règle hors du jeu.
bool lire(const void* ou, void* dans, size_t n) {
    SIZE_T lu = 0;
    return ReadProcessMemory(GetCurrentProcess(), ou, dans, n, &lu) && lu == n;
}

const uint8_t* programmeDe(uint32_t script) {
    __try {
        // Table des fils : on demande chaque fil par la table publique du moteur.
        const uint8_t* const* table = *reinterpret_cast<const uint8_t* const* const*>(g_jeu + 0x9DF7858);
        const uint16_t n = *reinterpret_cast<const uint16_t*>(g_jeu + 0x9DF7860);
        for (uint16_t i = 0; table && i < n && i < 2048; i++)
            if (table[i] && *reinterpret_cast<const uint32_t*>(table[i] + 0x2B8) == script)
                return *reinterpret_cast<const uint8_t* const*>(table[i] + 0x270);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}

void copierScript(uint32_t script) {
    if (!script || g_enq.nbCopies >= 64) return;
    for (unsigned i = 0; i < g_enq.nbCopies; i++)
        if (g_enq.copies[i] == script) return;
    g_enq.copies[g_enq.nbCopies++] = script;
    char t[120];
    const uint8_t* prog = programmeDe(script);
    uint8_t entete[0x180];
    if (!prog || !lire(prog, entete, sizeof entete)) {
        std::snprintf(t, sizeof t, "script %08X : programme introuvable", script);
        ecrireLigne(t);
        return;
    }
    const uint8_t* code;
    uint32_t taille;
    memcpy(&code, entete + 0xE8, 8);
    memcpy(&taille, entete + 0xF8, 4);
    if (!taille || taille > (16u << 20)) {
        std::snprintf(t, sizeof t, "script %08X : taille inattendue %u", script, taille);
        ecrireLigne(t);
        ecrireFichier("entete_inattendu.bin", entete, sizeof entete, false);
        return;
    }
    // Une marge après le code garde aussi ses tables (textes, natives) quand elles suivent.
    const size_t total = sizeof entete + taille + 0x40000;
    uint8_t* tampon = static_cast<uint8_t*>(VirtualAlloc(nullptr, total, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!tampon) return;
    memcpy(tampon, entete, sizeof entete);
    size_t fin = sizeof entete;
    while (fin < total) {  // page par page : une page illisible arrête la copie
        const size_t bout = total - fin < 4096 ? total - fin : 4096;
        if (!lire(code + (fin - sizeof entete), tampon + fin, bout)) break;
        fin += bout;
    }
    std::snprintf(t, sizeof t, "script_%08X.bin", script);
    ecrireFichier(t, tampon, fin, false);
    VirtualFree(tampon, 0, MEM_RELEASE);
    std::snprintf(t, sizeof t, "script %08X copié : %zu octets (code %u)", script, fin, taille);
    ecrireLigne(t);
}

// À chaque image : suit la voiture conduite et vide la file dans le fichier.
void suivreEnquete(Vehicle actuel) {
    if (!g_jeu) return;
    if (actuel.valid()) poserEnquete();
    if (!g_enq.active) return;
    static_assert(sizeof(Vehicle) == 16, "taille d'une entité");
    uint64_t v[2];
    memcpy(v, &actuel, 16);
    if (actuel.valid() && (v[0] != g_enq.voiture[0] || v[1] != g_enq.voiture[1])) {
        const uint32_t modele = vh::invoke<uint32_t>(0x6DEF2C9A2589560Cull, actuel);  // GET_ENTITY_MODEL
        AcquireSRWLockExclusive(&g_enq.verrou);
        memcpy(g_enq.voiture, v, 16);
        g_enq.modele[0] = modele;
        g_enq.modele[1] = 0;
        memset(g_enq.vus, 0, sizeof g_enq.vus);
        g_enq.nbVus = 0;
        ReleaseSRWLockExclusive(&g_enq.verrou);
        char t[80];
        std::snprintf(t, sizeof t, "==== voiture conduite, modèle %08X", modele);
        ecrireLigne(t);
        noterVoiture("au volant", actuel);
    }
    static Releve lot[512];
    AcquireSRWLockExclusive(&g_enq.verrou);
    const unsigned n = g_enq.nbFile, perdus = g_enq.perdus;
    memcpy(lot, g_enq.file, n * sizeof(Releve));
    g_enq.nbFile = g_enq.perdus = 0;
    ReleaseSRWLockExclusive(&g_enq.verrou);
    for (unsigned i = 0; i < n; i++) {
        const Releve& r = lot[i];
        char t[400];
        int k = std::snprintf(t, sizeof t, "%08X %s(", r.script, kObservees[r.native].nom);
        for (int a = kObservees[r.native].entite ? 2 : 0; a < r.nbArgs; a++)
            k += std::snprintf(t + k, sizeof t - k, " %llX", static_cast<unsigned long long>(r.args[a]));
        std::snprintf(t + k, sizeof t - k, " ) = %llX", static_cast<unsigned long long>(r.retour));
        ecrireLigne(t);
    }
    for (unsigned i = 0; i < n; i++) copierScript(lot[i].script);
    if (perdus) ecrireLigne("(relevés perdus : file pleine)");
}
