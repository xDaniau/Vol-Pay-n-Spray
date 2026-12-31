// Avec VISE, phoneScreenShow passe par son overlay DX12 : écran invisible si le joueur l'a coupé (Frame Gen).
// Ici, le mod fait l'image de l'écran, la confie au jeu par l'interface « game ui » de VISE, et le jeu l'affiche dans le téléphone.
// Avec le vrai ViceHook, rien de tout cela ne sert. Inclus par appli.h, dans le namespace du mod.
constexpr int kLargeur = 576, kHauteur = 1024;  // 9:16, comme la vitre du téléphone
constexpr uint32_t kViseDispo = 8, kViseCtx = 16, kViseAjouter = 144, kViseOuvertures = 384, kViseImage = 592,
                   kViseOccupe = 640;  // place dans la table
constexpr uint64_t kDessinerImage = 0x9F47B86CD5A28148ull;  // _DRAW_SCRIPT_SPRITE_WITH_UV
constexpr int kEchecsMax = 60, kEssaisMax = 1800;

struct Vise {
    bool present = false, actif = false, occupe = false, vue = false;
    uint32_t appli = 0;  // le numéro que VISE donne à notre appli
    bool icone = false;
    int echecs = 0, essais = 0;
    int (*lire)(void*, uint32_t) = nullptr;
    alignas(8) uint8_t table[1024]{};
    std::vector<uint8_t> pixels;  // l'écran de l'appli
    uint64_t cle = 0;
    bool aEnvoyer = false, sansVitre = false;
} g_vise;
template <class F> F viseFonction(uint32_t place) { return *reinterpret_cast<F*>(g_vise.table + place); }
void* viseCtx() { return *reinterpret_cast<void**>(g_vise.table + kViseCtx); }

bool chercherVise() {
    const HMODULE noyau = GetModuleHandleW(L"vise_core.dll");
    // Le vrai ViceHook peut tourner à côté de VISE : lui dessine déjà sur le téléphone.
    if (!noyau || !GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "vise_compat_vicehook_init")) return false;
    g_vise.lire = reinterpret_cast<int (*)(void*, uint32_t)>(GetProcAddress(noyau, "vise_core_get_gameui_api"));
    const auto connue = reinterpret_cast<BOOL (*)(uint64_t)>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "nativeExists"));
    return g_vise.lire && (!connue || connue(kDessinerImage));
}

bool lireVise() {
    uint32_t taille = 0;
    if (!g_vise.lire(g_vise.table, sizeof g_vise.table)) return false;
    std::memcpy(&taille, g_vise.table, sizeof taille);
    return taille >= kViseOccupe + 8 && *reinterpret_cast<uint32_t*>(g_vise.table + kViseDispo) && viseCtx() &&
           viseFonction<void*>(kViseImage) && viseFonction<void*>(kViseOccupe);
}

int viseEnvoyer(const char* nom, int l, int h, const void* pixels, uint64_t* cle) {
    return viseFonction<int (*)(void*, const char*, uint32_t, uint32_t, const void*, size_t, uint64_t*)>(kViseImage)(
        viseCtx(), nom, l, h, pixels, l * h * size_t{4}, cle);
}

// Inscrit l'appli chez VISE avec son vrai nom, puis avec son icône. ViceHook n'y donnerait que « vh_app_... » et l'image grise.
// Faux si VISE n'en veut pas.
bool viseInscrire(uint64_t iconeGrise) {
    if (g_vise.appli && g_vise.icone) return true;
    if (++g_vise.essais > kEssaisMax) return g_vise.appli != 0;
    if (!lireVise() || !viseFonction<void*>(kViseAjouter)) return true;
    const auto ajouter = viseFonction<int (*)(void*, const char*, const char*, uint64_t, uint32_t*)>(kViseAjouter);
    uint32_t id = 0;
    uint64_t cle = 0;
    // Le même nom de code met l'appli à jour au lieu d'en ajouter une autre. Téléphone rangé, VISE répond « plus tard » mais donne le numéro.
    if (!g_vise.appli) {
        ajouter(viseCtx(), "volpaynspray", "Vol auto", iconeGrise, &id);
        g_vise.appli = id;
    } else if (viseEnvoyer("volpaynspray_icone", kCoteIconeVise, kCoteIconeVise, kImageIconeVise, &cle) == 0 && cle) {
        ajouter(viseCtx(), "volpaynspray", "Vol auto", cle, &id);
        g_vise.icone = id == g_vise.appli;
        if (g_vise.icone) noter("VISE : nom et icône donnés au téléphone");
    }
    return true;
}

// VISE n'envoie pas « phone_select » : il compte les ouvertures de chaque appli, à relever ici à chaque image.
bool viseAppliLancee() {
    uint32_t lue = 0;
    return g_vise.appli && lireVise() && viseFonction<void*>(kViseOuvertures) &&
           viseFonction<int (*)(void*, uint32_t, uint32_t*)>(kViseOuvertures)(viseCtx(), g_vise.appli, &lue) == 0 && lue == g_vise.appli;
}

#include "vitre.h"

void melanger(uint8_t* d, uint32_t rgba, float couverture) {
    const float a = (rgba & 0xFF) / 255.0f * couverture, da = d[3] / 255.0f, s = a + da * (1 - a);
    if (a <= 0) return;
    for (int i = 0; i < 3; i++) {
        const float c = static_cast<float>(rgba >> (24 - 8 * i) & 0xFF);
        d[i] = static_cast<uint8_t>((c * a + d[i] * da * (1 - a)) / s + 0.5f);
    }
    d[3] = static_cast<uint8_t>(s * 255 + 0.5f);
}

void viseBoite(float x, float y, float l, float h, uint32_t rgba, float rayon) {
    const float x0 = x * kLargeur, y0 = y * kHauteur, w = l * kLargeur, t = h * kHauteur;
    const float r = std::min({rayon * kHauteur, w / 2, t / 2});
    for (int j = std::max(0, static_cast<int>(y0)); j < std::min(kHauteur, static_cast<int>(std::ceil(y0 + t))); j++)
        for (int i = std::max(0, static_cast<int>(x0)); i < std::min(kLargeur, static_cast<int>(std::ceil(x0 + w))); i++) {
            // Distance au bord du rectangle arrondi, pour un contour lisse.
            const float dx = std::fabs(i + 0.5f - x0 - w / 2) - w / 2 + r, dy = std::fabs(j + 0.5f - y0 - t / 2) - t / 2 + r;
            const float d = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - r;
            melanger(&g_vise.pixels[(j * kLargeur + i) * 4u], rgba, std::clamp(0.5f - d, 0.0f, 1.0f));
        }
}

// Windows écrit le texte en blanc sur noir ; sa luminosité sert de pochoir.
void viseTexte(const char* utf8, float x, float y, float taille, uint32_t rgba, int cote) {
    wchar_t mots[128];
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, mots, 128) - 1;
    if (n <= 0) return;
    const int px = static_cast<int>(taille * kHauteur + 0.5f), haut = px * 3 / 2, y0 = static_cast<int>(y * kHauteur + 0.5f);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), kLargeur, -haut, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP image = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    const HFONT police = CreateFontW(-px, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    if (image && police) {
        const HGDIOBJ avantImage = SelectObject(dc, image), avantPolice = SelectObject(dc, police);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        SetTextAlign(dc, TA_TOP | (cote == 1 ? TA_CENTER : cote == 2 ? TA_RIGHT : TA_LEFT));
        TextOutW(dc, static_cast<int>(x * kLargeur + 0.5f), 0, mots, n);
        GdiFlush();
        const uint8_t* s = static_cast<const uint8_t*>(bits);
        for (int j = 0; j < haut && y0 + j < kHauteur; j++)
            for (int i = 0; i < kLargeur; i++)
                if (const uint8_t c = s[(j * kLargeur + i) * 4 + 1])
                    melanger(&g_vise.pixels[((y0 + j) * kLargeur + i) * 4u], rgba, c / 255.0f);
        SelectObject(dc, avantPolice);
        SelectObject(dc, avantImage);
    }
    if (police) DeleteObject(police);
    if (image) DeleteObject(image);
    if (dc) DeleteDC(dc);
}

int viseDebut() {
    g_vise.pixels.assign(kLargeur * kHauteur * 4u, 0);
    return 1;
}
// À chaque image. Faux si l'écran de l'appli n'a pas pu être montré.
bool viseMontrer(Ped ped, ULONGLONG t, bool ouverte) {
    if (!ouverte && !g_vise.occupe) return true;
    if (!lireVise()) return false;
    // Tant que l'appli est ouverte, VISE ne doit pas tourner les pages du téléphone derrière elle.
    viseFonction<int (*)(void*, uint32_t, int32_t, const char*)>(kViseOccupe)(viseCtx(), g_vise.appli, ouverte, ouverte ? "Vol auto" : nullptr);
    g_vise.occupe = ouverte;
    if (!ouverte) return true;
    constexpr char kNom[] = "volpaynspray_ecran";  // en minuscules : le jeu la cherche par joaat(nom)
    if (g_vise.aEnvoyer) {
        uint64_t cle = 0;
        if (viseEnvoyer(kNom, kLargeur, kHauteur, g_vise.pixels.data(), &cle) == 0 && cle) {
            g_vise.cle = cle;
            g_vise.aEnvoyer = false;
        } else if (!g_vise.cle) {
            return false;  // sinon, l'image d'avant reste en attendant
        }
    }
    g_vise.sansVitre = !dessinerSurLaVitre(ped, t, g_vise.cle, joaat(kNom), kLargeur, kHauteur);
    if (!g_vise.vue) noter("téléphone : appli affichée par le jeu, sans l'overlay de VISE");
    g_vise.vue = true;
    return true;
}