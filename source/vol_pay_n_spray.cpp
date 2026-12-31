// Vol Pay 'n' Spray, V1.1. Plugin ViceHook pour GTA VI 1.0.2.1 (Suspect, ou un launcher avec VISE).
// À pied, à côté d'un véhicule réservé au garage : appli « Vol auto » du téléphone, J, ou LB + croix droite à la manette.
//   La voiture est remise dans l'état d'une voiture de rue verrouillée. Le joueur la vole
//   lui-même avec les commandes du jeu (cloner la clé, crocheter, briser la vitre).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "sdk/nativecaller.h"
#pragma comment(lib, "gdi32")
#pragma comment(lib, "user32")

namespace {
constexpr DWORD kTouche = 'J';
constexpr float kDistance = 8.0f;      // mètres
constexpr float kAbandon = 60.0f;             // au-delà, on oublie la voiture
constexpr float kPortiere = 3.5f;              // on note l'état de la voiture à cette distance
constexpr ULONGLONG kAttenteMs = 5000;        // J appuyé trop tôt : on cherche encore pendant ce temps

// États de verrou du moteur (lus dans l'exécutable) : 3 refuse seulement le joueur,
// 7 autorise l'effraction et active l'antidémarrage (la clé à cloner).
constexpr int kOuvert = 1, kFerme = 2, kInterditJoueur = 3, kForcable = 7, kInaccessible = 10, kParPortiere = 11;
constexpr ULONGLONG kRechercheMs = 250;

#include "reglages.h"

bool g_demande = false;
bool g_lb = false;
bool g_monter = false;  // Y (ou F) vient d'être appuyé, hors de l'appli

// Signatures lues dans game_scarlett_master.exe 1.0.2.1.
Ped joueur() { return vh::invoke<Entity>(0x6471F11FF69D8A77ull); }
bool existe(Entity e) { return e.valid() && vh::invoke<bool>(0xD1F0E9882BD42914ull, e); }
Vector3 position(Entity e) { return vh::invoke<Vector3>(0x6C660BB25792A0F9ull, e, FALSE); }
Vehicle vehiculeDe(Ped p) { return vh::invoke<Entity>(0xE5D157829F6B52FEull, p, FALSE); }
bool siegeLibre(Vehicle v, int siege) { return vh::invoke<bool>(0x355B131B1FAD3E4Eull, v, siege); }
int verrou(Vehicle v) { return vh::invoke<int>(0xB0DB962C379802EBull, v); }
bool cleRequise(Vehicle v) { return vh::invoke<bool>(0x4ED3FB8C7EAA94AFull, v); }

// Le siège 99 n'existe pas : s'il est "libre", les sièges de ce véhicule ne sont pas chargés.
bool volantLibre(Vehicle v) { return !siegeLibre(v, 99) && siegeLibre(v, -1); }

// GET_CLOSEST_VEHICLE plante sur les véhicules sans sièges chargés : on parcourt la liste du jeu.
Vehicle plusProche(Ped ped) {
    Vehicle meilleur{};
    const int liste = vh::invoke<int>(0xCCDFF9A55E50E9F7ull, TRUE);  // CREATE_ITEMSET
    if (!liste) return meilleur;
    const Vector3 moi = position(ped);
    float record = kDistance;
    const int n = vh::invoke<int>(0xF9ACE1E1A64A83B4ull, moi, kDistance, liste, 2);  // 2 = véhicules
    for (int i = 0; i < n; i++) {
        const int item = vh::invoke<int>(0xF05489EDD8A5D1D3ull, i, liste);
        const Vehicle v = vh::invoke<Entity>(0x2B1050F111FB3F50ull, item);
        if (!v.valid()) continue;
        const Vector3 p = position(v);
        const float dx = p.x - moi.x, dy = p.y - moi.y, dz = p.z - moi.z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d <= record && volantLibre(v)) meilleur = v, record = d;
    }
    vh::invoke<void>(0xEFAB646D8ED43960ull, liste);  // DESTROY_ITEMSET, toujours
    return meilleur;
}

void noter(const char* texte) {
    char ligne[160];
    std::snprintf(ligne, sizeof ligne, "[Vol Pay'n'Spray] %s", texte);
    logLine(ligne);
}

void surTouche(DWORD touche, WORD, BYTE, BOOL, BOOL, BOOL avant, BOOL relachee) {
    if (touche == VK_GAMEPAD_LEFT_SHOULDER) g_lb = !relachee;
    if (touche == VK_GAMEPAD_B || touche == VK_BACK || touche == VK_ESCAPE) {
        g_app.retourTenu = !relachee;
        if (relachee || !avant) g_app.retourA = GetTickCount64();
    }
    if (relachee || avant) return;
    if (toucheAppli(touche)) return;
    if ((touche == VK_GAMEPAD_Y || touche == 'F') && !g_app.ouverte) g_monter = true;
    if (g_app.prete && !g_regl.raccourci) return;
    if (touche == kTouche || (touche == VK_GAMEPAD_DPAD_RIGHT && g_lb)) g_demande = true;
}

bool reserve(int etat) { return etat == kFerme || etat == kInterditJoueur || etat == kInaccessible; }
void poserVerrou(Vehicle v, int etat) { vh::invoke<void>(0xF8A2AA2669087595ull, v, etat); }

float distance(Entity a, Entity b) {
    const Vector3 p = position(a), q = position(b);
    const float dx = p.x - q.x, dy = p.y - q.y, dz = p.z - q.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// Lève ce qui empêche le joueur de toucher à la voiture, sans enlever la clé ni ouvrir.
void autoriser(Vehicle v) {
    vh::invoke<void>(0x93A7DA1AAB7FF2C7ull, v, TRUE);        // SET_VEHICLE_IS_CONSIDERED_BY_PLAYER
    vh::invoke<void>(0xC46B9C49394640EDull, v, Entity{}, 0);  // SET_VEHICLE_EXCLUSIVE_DRIVER : personne
    vh::invoke<void>(0xC46B9C49394640EDull, v, Entity{}, 1);
    vh::invoke<void>(0x9FD6C1648663E139ull, FALSE);          // _SET_SUPPRESS_VEHICLE_INTERACTIONS
    vh::invoke<void>(0xFB52909D66F4178Bull, v, FALSE);       // _PREVENT_ENTITY_INTERACTION
    vh::invoke<void>(0xEF7185CF3B34C7C6ull, v, FALSE);  // _SET_VEHICLE_NEVER_UNLOCKS
    vh::invoke<void>(0x5A45C32091206DB5ull, v, TRUE);   // _SET_CAN_BE_ENTERED_BY_PLAYER
    vh::invoke<void>(0x8EC5D56B9177B454ull, v, FALSE);  // SET_VEHICLE_UNDRIVEABLE
    vh::invoke<void>(0x294E68AB82610485ull, v, FALSE);  // FREEZE_ENTITY_POSITION
    if (vh::invoke<bool>(0xD77E69A98E3441C5ull, 0, v)) {  // interaction bloquée pour le joueur ?
        logLine("[Vol Pay'n'Spray] interaction bloquée sur ce véhicule : levée");
        vh::invoke<void>(0xB75562FC1AFDD722ull, 0, v, FALSE);
    }
}

// Lecture directe du moteur, pour ce qu'aucune native n'expose. Chaque fonction est vérifiée
// octet par octet avant usage : avec une autre version du jeu, tout ceci reste inactif.
struct Fonction { uint32_t rva; uint64_t octets; };
constexpr Fonction kVehicule{0xD35050, 0x2276E820EC834856ull}, kPerso{0x526E340, 0x8F86E820EC834856ull},
    kVerrou{0xF7490, 0x158D4800000511B8ull}, kPropulsion{0x50572A0, 0x3D003E000025C889ull},
    kForcer{0x6035A0, 0x5756544156415741ull}, kOption{0x18002F0, 0x28EC834853555756ull},
    kAcces{0x50E6B20, 0x058B38EC83485756ull}, kMouvement{0x6E4300, 0x3041B60F28EC8348ull},
    kPorte{0x96C700, 0xCE894820EC834856ull}, kPersoC{0x4DD7540, 0x3D003E000025C889ull},
    kAnim{0x13E6420, 0x48EC834853555756ull}, kDrapeau{0x5430E70, 0xE8D68920EC834856ull},
    kBloque{0xD66160, 0x8348535557565641ull};
constexpr Fonction kZone{0xD662A0, 0x4820EC8348535756ull};  // « effraction interdite ici ? »
constexpr uint32_t kReserveGarage = 0x10;                   // bit présent sur les voitures du Pay 'n' Spray seulement
constexpr uint32_t kEffractionInterdite = 0x7C;             // indicateur du personnage lu avant de proposer le vol
constexpr uint32_t kVolable = 0x04000000;  // bit exigé par le jeu pour proposer le vol à la portière

// Véhicule de décor : le jeu le prépare (0x19B87D0) avec ces marques et la raison 10 « inutilisable ».
// SET_VEHICLE_UNDRIVEABLE ne lève que la raison 1.
constexpr Fonction kRaison{0xDB01A0, 0x8148535557565641ull};  // (verrou, raison, poser ?)
constexpr uint32_t kRaisons = 0xF74, kRaisonDecor = 10;       // une raison par bit
constexpr uint32_t kDecor10 = 0x88, kDecor14 = 0x01400000;

uint8_t* g_jeu = nullptr;
uint8_t* g_jeu_code = nullptr;  // même base, gardée pour remettre le code d'origine

template <class R, class... A> R appeler(const Fonction& f, A... a) {
    return reinterpret_cast<R (*)(A...)>(g_jeu + f.rva)(a...);
}

bool verifierMoteur(uint8_t* base) {
    if (!base) return false;
    __try {
        for (const Fonction* f : {&kVehicule, &kPerso, &kVerrou, &kPropulsion, &kForcer, &kOption, &kAcces, &kMouvement, &kPorte,
                                  &kPersoC, &kAnim, &kDrapeau, &kBloque})
            if (*reinterpret_cast<const uint64_t*>(base + f->rva) != f->octets) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Détour de kZone : répond « non » pour la seule voiture visée, laisse le jeu répondre pour toutes les autres.
// Le code d'origine est remis au déchargement du plugin.
struct Detour {
    uint8_t* fonction = nullptr;
    uint8_t* relais = nullptr;
    void* volatile* voiture = nullptr;
} g_zone;

bool ecrireCode(uint8_t* ou, uint64_t octets) {
    DWORD avant;
    if (!VirtualProtect(ou, 8, PAGE_EXECUTE_READWRITE, &avant)) return false;
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(ou), static_cast<LONG64>(octets));  // d'un seul coup
    VirtualProtect(ou, 8, avant, &avant);
    FlushInstructionCache(GetCurrentProcess(), ou, 8);
    return true;
}

uint8_t* allouerPres(uint8_t* base, size_t taille = 4096) {
    for (uint64_t pas = 0x10000; pas < 0x70000000; pas += 0x10000) {
        const uint64_t b = reinterpret_cast<uint64_t>(base);
        if (b <= pas) break;
        if (void* p = VirtualAlloc(reinterpret_cast<void*>(b - pas), taille, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))
            return static_cast<uint8_t*>(p);
    }
    return nullptr;
}

bool poserDetour() {
    if (g_zone.fonction) return true;
    uint8_t* f = g_jeu + kZone.rva;
    if (*reinterpret_cast<uint64_t*>(f) != kZone.octets) return false;
    uint8_t* r = allouerPres(g_jeu);
    if (!r) return false;
    uint8_t code[] = {0x48, 0x3B, 0x15, 0x21, 0, 0, 0,           // cmp rdx, [voiture]
                      0x75, 0x03,                                // jne suite
                      0x31, 0xC0, 0xC3,                          // xor eax, eax ; ret
                      0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20,  // début d'origine
                      0xFF, 0x25, 0, 0, 0, 0};                   // jmp [adresse qui suit]
    static_assert(sizeof code == 25, "taille du relais");
    memcpy(r, code, sizeof code);
    uint8_t* suite = f + 7;
    memcpy(r + 25, &suite, 8);
    g_zone.voiture = reinterpret_cast<void* volatile*>(r + 40);  // 7 + 0x21
    *g_zone.voiture = nullptr;
    const int32_t saut = static_cast<int32_t>(r - (f + 5));
    uint64_t octets = kZone.octets;
    uint8_t* o = reinterpret_cast<uint8_t*>(&octets);
    o[0] = 0xE9;
    memcpy(o + 1, &saut, 4);
    o[5] = o[6] = 0x90;
    if (!ecrireCode(f, octets)) return false;
    g_zone.fonction = f;
    g_zone.relais = r;  // jamais libéré : un appel peut être en cours dedans
    return true;
}

void viserZone(void* voiture) {
    if (g_zone.voiture) *g_zone.voiture = voiture;
}

void retirerDetour() {
    if (!g_zone.fonction) return;
    viserZone(nullptr);
    // Seulement si c'est encore notre saut : un autre mod a pu passer après.
    int32_t saut;
    memcpy(&saut, g_zone.fonction + 1, 4);
    if (g_zone.fonction[0] == 0xE9 && g_zone.fonction + 5 + saut == g_zone.relais) ecrireCode(g_zone.fonction, kZone.octets);
    g_zone.fonction = nullptr;
}

struct Etat {
    uint32_t verrou10 = 0, verrou14 = 0, propulsion10 = 0, inutilisable = 0;
    int forcer = -1, option = -1, acces = -1, mouvement = -1, anim = -1, drapeau = -1, bloque = -1, zone = -1;
};

struct Acteurs {
    uint8_t *veh, *perso, *verrouC, *propulsion, *persoC;
    uint32_t idPerso;
    int porte;
};

bool resoudre(Ped ped, Vehicle v, Acteurs* a) {
    a->veh = appeler<uint8_t*>(kVehicule, &v);
    a->perso = appeler<uint8_t*>(kPerso, &ped);
    if (!a->veh || !a->perso) return false;
    const uint32_t id = *reinterpret_cast<uint32_t*>(a->veh + 0x9C);
    a->idPerso = *reinterpret_cast<uint32_t*>(a->perso + 0x9C);
    a->verrouC = appeler<uint8_t*>(kVerrou, id);
    a->propulsion = appeler<uint8_t*>(kPropulsion, id);
    a->persoC = appeler<uint8_t*>(kPersoC, a->idPerso);
    a->porte = appeler<int>(kPorte, a->veh);
    return a->verrouC != nullptr;
}

int optionDuJeu(const Acteurs& a) { return appeler<uint8_t>(kOption, a.perso, a.veh, a.porte) & 1; }
int zoneInterdite(const Acteurs& a) { return appeler<uint8_t>(kZone, a.perso, a.veh, 1) & 1; }

bool moteurPerdu() {
    g_jeu = nullptr;  // on n'insiste pas
    logLine("[Vol Pay'n'Spray] lecture du moteur impossible : désactivée");
    return false;
}

bool lireMoteur(Ped ped, Vehicle v, Etat* e) {
    if (!g_jeu) return false;
    __try {
        Acteurs a;
        if (!resoudre(ped, v, &a)) return false;
        e->verrou10 = *reinterpret_cast<uint32_t*>(a.verrouC + 0x10);
        e->verrou14 = *reinterpret_cast<uint32_t*>(a.verrouC + 0x14);
        e->inutilisable = *reinterpret_cast<uint32_t*>(a.verrouC + kRaisons);
        if (a.propulsion) e->propulsion10 = *reinterpret_cast<uint32_t*>(a.propulsion + 0x10);
        e->forcer = appeler<uint8_t>(kForcer, a.verrouC, a.perso, 0, 0) & 1;
        e->acces = appeler<uint8_t>(kAcces, a.veh, a.perso) & 1;
        e->mouvement = appeler<uint8_t>(kMouvement, a.veh) & 1;
        e->anim = appeler<uint8_t>(kAnim, a.perso, a.veh, 0xD33191A4u, a.porte) & 1;
        e->drapeau = appeler<uint8_t>(kDrapeau, a.idPerso, kEffractionInterdite) & 1;
        e->bloque = appeler<uint8_t>(kBloque, a.verrouC, a.perso, 1, 0) & 1;
        e->zone = zoneInterdite(a);
        e->option = optionDuJeu(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return moteurPerdu();
    }
}

void leverDrapeau(const Acteurs& a) {
    if (a.persoC) *reinterpret_cast<uint32_t*>(a.persoC + 0x55C + 4 * (kEffractionInterdite / 32)) &= ~(1u << (kEffractionInterdite % 32));
}

// Un véhicule d'exposition redevient un véhicule normal.
void leverDecor(const Acteurs& a, unsigned* leves) {
    uint32_t* m10 = reinterpret_cast<uint32_t*>(a.verrouC + 0x10);
    uint32_t* m14 = reinterpret_cast<uint32_t*>(a.verrouC + 0x14);
    const uint32_t* raisons = reinterpret_cast<const uint32_t*>(a.verrouC + kRaisons);
    const bool raison = (*raisons >> kRaisonDecor) & 1;
    if (!raison && (*m10 & kDecor10) != kDecor10) return;
    if (raison && *reinterpret_cast<const uint64_t*>(g_jeu + kRaison.rva) == kRaison.octets)
        appeler<void>(kRaison, a.verrouC, static_cast<int>(kRaisonDecor), 0);
    *m10 &= ~(kDecor10 | kReserveGarage);
    *m14 &= ~kDecor14;
    if (!(*leves & 8)) noter((*raisons >> kRaisonDecor) & 1 ? "véhicule de décor : raison 10 toujours là" : "véhicule de décor : rendu utilisable");
    *leves |= 8;
}

// Le jeu refuse encore le vol à la portière : on lève la condition qui bloque, et elle seule.
void debloquer(Ped ped, Vehicle v, unsigned* leves, bool moto) {
    if (!g_jeu) return;
    __try {
        Acteurs a;
        if (!resoudre(ped, v, &a)) return;
        *reinterpret_cast<uint32_t*>(a.verrouC + 0x14) |= kVolable;
        leverDecor(a, leves);
        if (zoneInterdite(a) && poserDetour()) {
            viserZone(a.veh);
            if (!(*leves & 1)) logLine("[Vol Pay'n'Spray] effraction interdite dans cette zone : levée pour cette voiture");
            *leves |= 1;
        }
        if (appeler<uint8_t>(kDrapeau, a.idPerso, kEffractionInterdite) & 1) {
            leverDrapeau(a);
            if (!(*leves & 2)) logLine("[Vol Pay'n'Spray] effraction interdite au personnage : levée");
            *leves |= 2;
        }
        uint32_t* bits = reinterpret_cast<uint32_t*>(a.verrouC + 0x10);
        if (moto && (*bits & kReserveGarage)) {
            // Le jeu écarte les véhicules réservés quand Y cherche où monter ; sur une moto, l'option de vol ne peut pas le confirmer.
            *bits &= ~kReserveGarage;
            if (!(*leves & 4)) noter("moto réservée au garage : levé");
            *leves |= 4;
        } else if ((*bits & kReserveGarage) && !optionDuJeu(a)) {
            *bits &= ~kReserveGarage;
            if (optionDuJeu(a)) {
                if (!(*leves & 4)) logLine("[Vol Pay'n'Spray] voiture réservée au garage : levé");
                *leves |= 4;
            } else {
                *bits |= kReserveGarage;  // ce n'était pas ça : on ne change rien
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        moteurPerdu();
    }
}

// Cet indicateur se repose à chaque image : on le lève à chaque image, une fois identifié.
void maintenirDrapeau(Ped ped, Vehicle v) {
    if (!g_jeu) return;
    __try {
        Acteurs a;
        if (resoudre(ped, v, &a)) leverDrapeau(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        moteurPerdu();
    }
}

#include "enquete.h"
#include "location.h"
#include "porte.h"

bool gereCles(Vehicle v) { return vh::invoke<bool>(0xD7975CEE62DF45D9ull, v); }

void journalEtat(const char* quand, Ped ped, Vehicle v) {
    char ligne[400];
    int n = std::snprintf(ligne, sizeof ligne, "[Vol Pay'n'Spray] %s : verrou=%d, clé requise=%d, gère les clés=%d, attaché=%d, vol=%d",
                          quand, verrou(v), cleRequise(v) ? 1 : 0, gereCles(v) ? 1 : 0,
                          vh::invoke<bool>(0x40A63F48119529C5ull, v) ? 1 : 0,
                          vh::invoke<bool>(0x1A7C08EC2F2AD549ull, v, ped) ? 1 : 0);  // _GET_VEHICLE_PED_WOULD_STEAL
    Etat e;
    if (lireMoteur(ped, v, &e))
        std::snprintf(ligne + n, sizeof ligne - n, " | %08X %08X %08X forcer=%d option=%d acces=%d mouvement=%d anim=%d drapeau=%d bloque=%d zone=%d inutilisable=%03X", e.verrou10,
                      e.verrou14, e.propulsion10, e.forcer, e.option, e.acces, e.mouvement, e.anim, e.drapeau, e.bloque, e.zone, e.inutilisable);
    logLine(ligne);
}

// Vrai dès que le joueur a commencé à ouvrir, forcer ou cloner : le mod ne touche alors plus à rien.
bool enTrainDeVoler(Ped ped) {
    return vh::invoke<Entity>(0x27C85A0306D96E51ull, ped, FALSE).valid() ||  // GET_VEHICLE_PED_IS_ENTERING
           vh::invoke<bool>(0xEA1AD4B9D17F9CB9ull, ped);                     // _IS_PED_STEALING_ANY_VEHICLE
}

bool accesAccorde(Ped ped, Vehicle v) {
    if (!g_jeu) return false;
    __try {
        Acteurs a;
        return resoudre(ped, v, &a) && (appeler<uint8_t>(kAcces, a.veh, a.perso) & 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return moteurPerdu();
    }
}

// Une voiture dont le joueur a déjà l'accès (location par exemple) ne se force pas : on retire ce droit.
// Seulement à l'appui sur J : cloner la clé peut aussi donner l'accès, et celui-là doit rester.
void retirerAcces(Ped ped, Vehicle v) {
    if (!accesAccorde(ped, v)) return;
    vh::invoke<void>(0xBF4D48DAFE1A0EC1ull, v);  // _CLEAR_CUSTOM_VEHICLE_ACCESS_FLAGS
    if (accesAccorde(ped, v)) vh::invoke<void>(0xCCCFF4730001EA4Bull, v, ped, 0);  // _SET_ENTITY_ACCESS_TO_VEHICLE
    logLine(accesAccorde(ped, v) ? "[Vol Pay'n'Spray] accès déjà accordé au joueur : impossible à retirer"
                                 : "[Vol Pay'n'Spray] accès déjà accordé au joueur : retiré");
}

// Moto ou quad : pas de portière, donc pas d'animation d'effraction, et le jeu ne propose jamais de forcer.
bool estMoto(Ped ped, Vehicle v) {
    Etat e;
    const bool lu = lireMoteur(ped, v, &e);
    if (lu && e.anim != 0) return false;
    const int classe = vh::invoke<int>(0xB9A1D69F41F0839Eull, v);  // GET_VEHICLE_CLASS
    bool moto = classe == 8;                                       // VC_MOTORCYCLE
    if (lu && !moto) {
        const uint64_t modele = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, v);  // GET_ENTITY_MODEL
        moto = vh::invoke<bool>(0xDEDA33888CCE42E0ull, modele) ||                 // IS_THIS_MODEL_A_BIKE
               vh::invoke<bool>(0xEAFCEB0E8164EABFull, modele);                   // IS_THIS_MODEL_A_QUADBIKE
    }
    if (!lu && !moto) return false;
    char l[120];
    std::snprintf(l, sizeof l, "sans animation de portière : classe %d, %s", classe, moto ? "moto, antivol levé" : "pas une moto");
    noter(l);
    return moto;
}

// Ce que le jeu répond à « peut-il monter ? », pour le journal : lecture seule.
constexpr Fonction kMonter{0x3840460, 0x78EC834853555756ull};
constexpr uint32_t kAnimMonter = 0x41C7B141;
void journalMoto(Ped ped, Vehicle v) {
    if (!g_jeu || *reinterpret_cast<const uint64_t*>(g_jeu + kMonter.rva) != kMonter.octets) return;
    char l[200];
    __try {
        Acteurs a;
        if (!resoudre(ped, v, &a)) return;
        int n = std::snprintf(l, sizeof l, "moto : accès %d ; monter/strict/anim/forcer par accès :", a.porte);
        for (int p = 0; p < 4; p++)
            n += std::snprintf(l + n, sizeof l - n, " %d%d%d%d", appeler<uint8_t>(kMonter, a.perso, a.veh, p, 0) & 1,
                               appeler<uint8_t>(kMonter, a.perso, a.veh, p, 1) & 1, appeler<uint8_t>(kAnim, a.perso, a.veh, kAnimMonter, p) & 1,
                               appeler<uint8_t>(kAnim, a.perso, a.veh, 0xD33191A4u, p) & 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::snprintf(l, sizeof l, "moto : réponse du jeu illisible");
    }
    noter(l);
}

// Le joueur a demandé à monter et le jeu n'a rien lancé : on demande sa propre animation, sans délai (donc jamais de téléportation).
struct Montee { ULONGLONG a = 0, bilan = 0; } g_montee;
void suivreMontee(Ped ped, Vehicle v, bool demande, bool enVol, ULONGLONG t) {
    if (enVol) {
        if (g_montee.a || g_montee.bilan) noter("moto : le personnage monte");
        g_montee = {};
        return;
    }
    if (demande && !g_montee.a && distance(ped, v) <= kPortiere) g_montee.a = t + 500;
    if (g_montee.a && t >= g_montee.a) {
        g_montee.a = 0;
        if (verrou(v) != kOuvert || distance(ped, v) > kPortiere) return;
        journalMoto(ped, v);
        vh::invoke<void>(0xB92F63573DF1AF55ull, ped, v, -1, -1, 1.0f, 0);  // TASK_ENTER_VEHICLE
        noter("moto : Y sans effet, montée demandée au jeu");
        g_montee.bilan = t + 3000;
    }
    if (g_montee.bilan && t >= g_montee.bilan) {
        g_montee.bilan = 0;
        noter("moto : le jeu n'a pas lancé la montée");
    }
}

// La clé reste demandée : le joueur monte normalement, puis démarre sans clé.
void ouvrirMoto(Vehicle v) {
    poserVerrou(v, kOuvert);
    vh::invoke<void>(0xE0EF4FFB6A7C23C7ull, v, TRUE);  // _SET_VEHICLE_NEEDS_KEYS
}

// Si le jeu ne lance pas le démarrage sans clé, on ne laisse pas le joueur bloqué sur une moto morte.
struct Demarrage { Vehicle moto{}; ULONGLONG limite = 0; } g_dem;
void suivreDemarrage(Vehicle actuel, ULONGLONG t) {
    if (!g_dem.limite) return;
    if (!(actuel == g_dem.moto)) { g_dem.limite = 0; return; }
    if (t < g_dem.limite || vh::invoke<bool>(0xEC62D94C3159124Cull, joueur(), actuel)) return;  // IS_PED_HOTWIRING_VEHICLE
    g_dem.limite = 0;
    if (!cleRequise(actuel)) return;
    vh::invoke<void>(0xE0EF4FFB6A7C23C7ull, actuel, FALSE);
    noter("moto : clé encore demandée après 8 s, levée");
}

// Même état que les voitures garées que le jeu verrouille lui-même : effraction permise et clé à cloner.
// Vrai pour une moto, laissée ouverte.
bool commeDansLaRue(Ped ped, Vehicle v, unsigned* leves) {
    autoriser(v);
    const bool moto = estMoto(ped, v);
    if (moto) ouvrirMoto(v);
    else {
        poserVerrou(v, kForcable);
        vh::invoke<void>(0xE0EF4FFB6A7C23C7ull, v, TRUE);  // _SET_VEHICLE_NEEDS_KEYS
    }
    retirerAcces(ped, v);
    debloquer(ped, v, leves, moto);
    return moto;
}

#include "invite.h"
#include "appli.h"

void script() {
    uint8_t* base = static_cast<uint8_t*>(getGameBase());
    g_jeu = g_jeu_code = verifierMoteur(base) ? base : nullptr;
    logLine(g_jeu ? "[Vol Pay'n'Spray] V1.1 prête (moteur reconnu)"
                  : "[Vol Pay'n'Spray] V1.1 prête (moteur non reconnu)");
    lireReglages();
    preparerAppli();
    ULONGLONG rappel = 0, prochainEtat = 0, attente = 0, prochaine = 0;
    bool relance = false, vol = false, ouverte = false, moto = false;
    int etatsNotes = 0;
    unsigned leves = 0;  // conditions levées : 1 zone, 2 personnage, 4 voiture
    Vehicle cible{};
    for (;;) {
        WAIT(0);
        if (!cible.valid()) viserZone(nullptr);
        const Ped ped = joueur();
        if (!existe(ped)) {
            suivreAppli(ped, {}, GetTickCount64());
            g_demande = false;
            cible = {};
            attente = 0;
            continue;
        }
        const Vehicle actuel = vehiculeDe(ped);
        const ULONGLONG t = GetTickCount64();
        suivreAppli(ped, actuel, t);
        const bool demande = g_demande;
        g_demande = false;
        suivreEnquete(actuel);
        suivreLocations(ped, actuel, t);
        suivrePorte(ped, actuel, t);
        suivreDemarrage(actuel, t);

        // J vise la voiture libre la plus proche. S'il n'y en a pas encore, on continue de chercher un moment.
        if (demande && !actuel.valid() && !enTrainDeVoler(ped)) {
            attente = t + kAttenteMs;
            prochaine = 0;
        } else if (demandeAutomatique(ped, actuel, cible, t) && !attente && !enTrainDeVoler(ped)) {
            attente = t + 2 * kRechercheMs;
            prochaine = 0;
        }
        if (attente && actuel.valid()) attente = 0;
        if (attente && t >= prochaine) {
            prochaine = t + kRechercheMs;
            const Vehicle v = plusProche(ped);
            if (existe(v)) {
                attente = 0;
                dire("C'est prêt, range le téléphone");
                g_app.finie = true;
                // Déjà visée et déjà ouverte par le joueur : surtout ne pas la reverrouiller.
                if (!(v == cible && ouverte)) {
                    journalEtat("avant", ped, v);
                    leves = 0;
                    viserZone(nullptr);
                    moto = commeDansLaRue(ped, v, &leves);
                    g_montee = {};
                    if (moto) journalMoto(ped, v);
                    journalEtat("après", ped, v);
                    cible = v;
                    prochainEtat = 0;
                    etatsNotes = 0;
                    relance = vol = ouverte = false;
                    rappel = t + kRechercheMs;
                }
            } else if (t + kRechercheMs >= attente) {
                attente = 0;
                noter("Aucun véhicule libre à portée");
                dire("Aucun véhicule libre à portée");
            }
        }

        suivreInteractions(ped, cible, t);
        if (!cible.valid()) suivrePrises(ped, actuel, t);
        const bool monter = g_monter;
        g_monter = false;
        if (!cible.valid()) continue;
        if (!existe(cible)) {
            cible = {};
            continue;
        }

        // Le script du garage peut remettre ses interdictions : on les relève.
        // Jamais pendant que le personnage entre : ça casserait l'animation.
        const bool enVol = enTrainDeVoler(ped);
        if (!enVol) {
            vh::invoke<void>(0x93A7DA1AAB7FF2C7ull, cible, TRUE);  // SET_VEHICLE_IS_CONSIDERED_BY_PLAYER, à chaque image
            if (t >= rappel) {
                rappel = t + kRechercheMs;
                autoriser(cible);
                if (moto || verrou(cible) == kForcable) debloquer(ped, cible, &leves, moto);
            }
            if (leves & 2) maintenirDrapeau(ped, cible);
        }
        if (moto) suivreMontee(ped, cible, monter, enVol || actuel == cible, t);
        const int etat = verrou(cible);
        if (etat == kOuvert || etat == kParPortiere) ouverte = true;  // le joueur a cloné ou forcé
        if (reserve(etat)) {
            // Ce que le joueur a déjà ouvert reste ouvert.
            if (moto) ouvrirMoto(cible);
            else {
                if (ouverte) vh::invoke<void>(0xE0EF4FFB6A7C23C7ull, cible, FALSE);  // _SET_VEHICLE_NEEDS_KEYS
                poserVerrou(cible, ouverte ? kOuvert : kForcable);
            }
            if (!relance) noter("le garage a remis son verrou : relevé");
            relance = true;
        }
        if (actuel == cible) {
            // vehiculeDe compte aussi la montée : on attend d'être vraiment au volant.
            if (vh::invoke<Entity>(0x8F49AC9944BF22DDull, cible, -1) == ped) {
                journalEtat("au volant", ped, cible);
                noter("Véhicule volé !");
                g_loc.volee = cible;
                if (moto) g_dem.moto = cible, g_dem.limite = t + 8000;
                cible = {};
            }
            continue;
        }
        if (actuel.valid() || distance(ped, cible) > kAbandon) {
            cible = {};
            continue;
        }
        if (enVol) {
            if (!vol) journalEtat("le joueur vole la voiture", ped, cible);
            vol = true;
        } else if (etatsNotes < 5 && t >= prochainEtat && distance(ped, cible) <= kPortiere) {
            prochainEtat = t + 2000;
            etatsNotes++;
            journalEtat("à la portière", ped, cible);
        }
    }
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD raison, LPVOID) {
    if (raison == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, script);
        keyboardHandlerRegister(surTouche);
    } else if (raison == DLL_PROCESS_DETACH) {
        retirerAppli();
        libererInteractions();
        retirerRefusGarage();
        retirerEnquete();
        retirerDetour();
        keyboardHandlerUnregister(surTouche);
        scriptUnregister(module);
    }
    return TRUE;
}
