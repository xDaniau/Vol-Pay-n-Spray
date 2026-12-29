// Réglages de l'appli du téléphone, gardés dans mods\VolPayNSpray.ini. Inclus par vol_pay_n_spray.cpp, dans son namespace.
enum Touche { kRien, kHaut, kBas, kGauche, kDroite, kValider_, kRetour };

struct Reglages {
    bool automatique = false;
    bool raccourci = false;  // J, ou LB + croix droite ; toujours actif si l'appli est indisponible
    int supplement = 75;    // en plus du prix payé au garage pour une location volée
    char fichier[MAX_PATH] = "";
} g_regl;

struct EtatAppli {
    bool prete = false;    // la tuile est posée
    bool ouverte = false;  // notre écran est affiché
    bool finie = false;    // voiture prête : Retour va au jeu et range le téléphone
    bool mission = false;
    bool retourTenu = false, retenirRetour = false;
    ULONGLONG retourA = 0;  // dernier appui ou relâchement de Retour
    int choix = 0, affiche = 0;
    int nom = 0, ecran = 0;  // calques
    int abonnements[3] = {};
    Touche touche = kRien;
    ULONGLONG ouverteA = 0, retenirJusque = 0, prochainEtat = 0, prochainAuto = 0;
    char message[64] = "", etat[64] = "", dessine[256] = "";
    Vehicle conduites[8]{};
    unsigned nbConduites = 0;
} g_app;

void dire(const char* texte) { std::snprintf(g_app.message, sizeof g_app.message, "%s", texte); }

void lireReglages() {
    char local[MAX_PATH];
    const DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", local, sizeof local);
    if (!n || n > 180) return;
    std::snprintf(g_regl.fichier, sizeof g_regl.fichier, "%s\\VIctorySuspect\\mods\\VolPayNSpray.ini", local);
    g_regl.automatique = GetPrivateProfileIntA("reglages", "automatique", 0, g_regl.fichier) != 0;
    g_regl.raccourci = GetPrivateProfileIntA("reglages", "raccourci", 0, g_regl.fichier) != 0;
    const int s = GetPrivateProfileIntA("reglages", "supplement", 75, g_regl.fichier);
    g_regl.supplement = s < 0 || s > 100 ? 75 : s;
}

void garderReglage(const char* nom, int valeur) {
    char v[16];
    std::snprintf(v, sizeof v, "%d", valeur);
    if (g_regl.fichier[0]) WritePrivateProfileStringA("reglages", nom, v, g_regl.fichier);
}

// Vrai si la touche est pour l'appli : le vol au raccourci ne la voit pas.
bool toucheAppli(DWORD touche) {
    if (!g_app.ouverte) return false;
    Touche a = kRien;
    switch (touche) {
        case VK_UP: case VK_GAMEPAD_DPAD_UP: a = kHaut; break;
        case VK_DOWN: case VK_GAMEPAD_DPAD_DOWN: a = kBas; break;
        case VK_LEFT: case VK_GAMEPAD_DPAD_LEFT: a = kGauche; break;
        case VK_RIGHT: case VK_GAMEPAD_DPAD_RIGHT: a = kDroite; break;
        case VK_RETURN: case VK_GAMEPAD_A: a = kValider_; break;
        case VK_BACK: case VK_GAMEPAD_B: a = kRetour; break;
        default: return false;
    }
    // L'appui qui vient d'ouvrir l'appli ne doit rien valider.
    if (GetTickCount64() >= g_app.ouverteA + 300) g_app.touche = a;
    return true;
}
