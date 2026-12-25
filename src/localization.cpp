#include "localization.h"

static const char *const STRINGS[LANG_COUNT][STR_COUNT] = {
    // ITALIANO
    {
        "Edizione HD 3D per Xbox 360",
        "Nuova Città",
        "Scenari Classici",
        "Città Classiche",
        "Carica Partita",
        "Opzioni",
        "Riprendi",
        "Salva Città",
        "Bilancio e Tasse",
        "Valutazione",
        "Grafici Storici",
        "Disastri",
        "Nuova Mappa",
        "Menu Principale",
        "Esci dal Gioco",

        "Fondi",
        "Pop.",
        "Anno",
        "PAUSA",
        "NO CORRENTE",
        "ELETTRIFICATO",
        "Costo",
        "Gratis",

        "Zone",
        "Trasporti",
        "Servizi",
        "Energia",
        "Terreno",

        "Diorama 3D",
        "Isometrica",
        "Dall'Alto HD",
        "Panoramica",

        "Ciclo Auto",
        "Giorno",
        "Tramonto",
        "Notte",

        "Nessuna Mappa",
        "Rete Elettrica",
        "Densità Pop.",
        "Valore Terreni",
        "Criminalità",
        "Inquinamento",
        "Traffico",
        "Cop. Vigili",
        "Cop. Polizia",
        "Crescita",

        "Bilancio Comunale",
        "Aliquota Tasse",
        "Entrate Fiscali",
        "Strade e Trasporti",
        "Vigili del Fuoco",
        "Polizia Locale",
        "Saldo Netto",
        "Fondi Previsti",
        "Fondi Attuali",
        "Su/Giù seleziona  •  Sx/Dx regola  •  A applica  •  B chiudi",

        "Valutazione del Sindaco",
        "Consenso",
        "Categoria",
        "Popolazione",
        "Crescita Annua",
        "Valore Stimato",
        "Punteggio",
        "Problemi Principali",
        "I cittadini ti amano!",
        "I cittadini non ti amano!",

        "Grafici Andamento Città",
        "10 Anni",
        "120 Anni",
        "Residenziale",
        "Commerciale",
        "Industriale",
        "Finanze",
        "Criminalità",
        "Inquinamento",

        "Ispettore Zona",
        "Cella",
        "Tipo",
        "Energia",
        "Densità",
        "Valore",
        "Criminalità",
        "Inquinamento",
        "Crescita",
        "Traffico",

        "Controllo Disastri",
        "Scatena Incendio",
        "Provoca Alluvione",
        "Scatena Tornado",
        "Terremoto",
        "Attacco del Mostro",
        "Fusione Nucleare",

        "Impostazioni",
        "Lingua",
        "Orario / Luce",
        "Camera",
        "Bilancio Auto",
        "Bulldozer Auto",
        "Disastri Auto",
        "Volume Effetti",
        "Volume Musica",
        "Inverti Camera",
        "Sì",
        "No",

        "Salva Città",
        "Carica Città",
        "Slot",
        "Vuoto",
        "Città salvata!",
        "Errore salvataggio",
        "Città caricata!",
        "Errore caricamento",

        "Difficoltà",
        "Facile ($20.000)",
        "Media ($10.000)",
        "Difficile ($5.000)",
        "X: Rigenera Mappa",
        "A: Fonda Città",

        "LS Muovi  •  RS Ruota  •  LT/RT Zoom  •  A Costruisci  •  X Ispeziona  •  LB/RB Strumenti  •  Y Categorie  •  Back Mappe  •  Start Menu",
        "D-Pad/LS Muovi  •  A Conferma  •  B Indietro",
        "B Indietro",
        "Obiettivo Scenario",
        "Sviluppo",
    },
    // ENGLISH
    {
        "HD 3D Edition for Xbox 360",
        "New City",
        "Classic Scenarios",
        "Classic Cities",
        "Load Save",
        "Options",
        "Resume",
        "Save City",
        "Budget & Taxes",
        "Evaluation",
        "History Graphs",
        "Disasters",
        "Generate Map",
        "Main Menu",
        "Exit Title",

        "Funds",
        "Pop.",
        "Year",
        "PAUSE",
        "UNPOWERED",
        "POWERED",
        "Cost",
        "Free",

        "Zones",
        "Transit",
        "Civic",
        "Power",
        "Terrain",

        "Diorama 3D",
        "Isometric",
        "Top-Down HD",
        "Cinematic",

        "Auto Cycle",
        "Day",
        "Sunset",
        "Night",

        "No Overlay",
        "Power Grid",
        "Pop. Density",
        "Land Value",
        "Crime",
        "Pollution",
        "Traffic",
        "Fire Cover",
        "Police Cover",
        "Growth",

        "City Budget",
        "Tax Rate",
        "Tax Income",
        "Transit Fund",
        "Fire Dept.",
        "Police Dept.",
        "Net Cash Flow",
        "Projected Funds",
        "Current Funds",
        "Up/Down select  •  Left/Right adjust  •  A apply  •  B close",

        "Mayor Evaluation",
        "Approval",
        "City Class",
        "Population",
        "Annual Growth",
        "Assessed Value",
        "City Score",
        "Worst Problems",
        "Citizens approve!",
        "Citizens disapprove!",

        "City History Graphs",
        "10 Years",
        "120 Years",
        "Residential",
        "Commercial",
        "Industrial",
        "Cash Flow",
        "Crime",
        "Pollution",

        "Tile Inspector",
        "Cell",
        "Type",
        "Power",
        "Density",
        "Land Value",
        "Crime",
        "Pollution",
        "Growth",
        "Traffic",

        "Trigger Disasters",
        "Start Fire",
        "Trigger Flood",
        "Spawn Tornado",
        "Earthquake",
        "Monster Attack",
        "Nuclear Meltdown",

        "Settings",
        "Language",
        "Time of Day",
        "Camera",
        "Auto Budget",
        "Auto Bulldoze",
        "Auto Disasters",
        "SFX Volume",
        "Music Volume",
        "Invert Camera",
        "On",
        "Off",

        "Save City",
        "Load City",
        "Slot",
        "Empty",
        "City saved!",
        "Save failed",
        "City loaded!",
        "Load failed",

        "Difficulty",
        "Easy ($20,000)",
        "Medium ($10,000)",
        "Hard ($5,000)",
        "X: New Terrain",
        "A: Found City",

        "LS Move  •  RS Orbit  •  LT/RT Zoom  •  A Build  •  X Query  •  LB/RB Tools  •  Y Drawer  •  Back Overlays  •  Start Menu",
        "D-Pad/LS Move  •  A Select  •  B Back",
        "B Back",
        "Scenario Goal",
        "Developed",
    },
};

static const char *const MONTHS[LANG_COUNT][12] = {
    { "Gen", "Feb", "Mar", "Apr", "Mag", "Giu", "Lug", "Ago", "Set", "Ott", "Nov", "Dic" },
    { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" },
};

static const char *const TOOL_NAMES[LANG_COUNT][20] = {
    {
        "Residenziale", "Commerciale", "Industriale", "Vigili Fuoco", "Polizia",
        "Ispeziona", "Linea Elettr.", "Bulldozer", "Ferrovia", "Strada",
        "Stadio", "Parco", "Porto", "Centr. Carbone", "Centr. Nucleare",
        "Aeroporto", "Rete", "Acqua", "Terra", "Foresta"
    },
    {
        "Residential", "Commercial", "Industrial", "Fire Station", "Police Dept.",
        "Query", "Power Line", "Bulldozer", "Rail", "Road",
        "Stadium", "Park", "Seaport", "Coal Power", "Nuclear Power",
        "Airport", "Network", "Water", "Land", "Forest"
    },
};

static const char *const TOOL_DESCS[LANG_COUNT][20] = {
    {
        "Zona 3x3 per case e appartamenti",
        "Zona 3x3 per negozi e grattacieli",
        "Zona 3x3 per fabbriche e magazzini",
        "Protegge dagli incendi (3x3)",
        "Riduce la criminalità (3x3)",
        "Mostra dati dettagliati della cella",
        "Collega gli edifici alla corrente",
        "Demolisce edifici o spiana alberi",
        "Binari e ponti ferroviari",
        "Strade asfaltate e ponti",
        "Aumenta soddisfazione residenziale (4x4)",
        "Riduce inquinamento e alza valore",
        "Sbocco commerciale marittimo (4x4)",
        "Energia elettrica economica, inquina (4x4)",
        "Alta potenza pulita, rischio meltdown (4x4)",
        "Potenzia commercio e turismo (6x6)",
        "Rete infrastrutturale speciale",
        "Scava canali e bacini d'acqua",
        "Bonifica e crea terreno edificabile",
        "Pianta fitti alberi per purificare l'aria"
    },
    {
        "3x3 zone for homes and apartments",
        "3x3 zone for shops and skyscrapers",
        "3x3 zone for factories and warehouses",
        "Protects nearby area from fires (3x3)",
        "Reduces local crime rate (3x3)",
        "Inspect detailed stats of any tile",
        "Connects buildings to the power grid",
        "Clears buildings, rubble, and trees",
        "Rail tracks and railway bridges",
        "Paved roads and river bridges",
        "Boosts residential demand (4x4)",
        "Reduces pollution and boosts value",
        "Sea trade hub for industry (4x4)",
        "Affordable power, creates pollution (4x4)",
        "High clean power, meltdown risk (4x4)",
        "Boosts commercial growth (6x6)",
        "Special network tile",
        "Carve rivers, lakes, and coastlines",
        "Raise dry buildable land",
        "Plant lush forest to absorb pollution"
    },
};

static const char *const CITY_CLASSES[LANG_COUNT][6] = {
    { "Villaggio", "Paese", "Città", "Capitale", "Metropoli", "Megalopoli" },
    { "Village", "Town", "City", "Capital", "Metropolis", "Megalopolis" },
};

static const char *const PROBLEMS[LANG_COUNT][7] = {
    { "Criminalità", "Inquinamento", "Alloggi", "Tasse", "Traffico", "Disoccupazione", "Incendi" },
    { "Crime", "Pollution", "Housing", "Taxes", "Traffic", "Unemployment", "Fires" },
};

static const char *const LEVELS_DENSITY[LANG_COUNT][4] = {
    { "Bassa", "Media", "Alta", "Molto Alta" },
    { "Low", "Medium", "High", "Very High" },
};

static const char *const LEVELS_VALUE[LANG_COUNT][4] = {
    { "Degradato", "Popolare", "Medio", "Alto" },
    { "Slum", "Lower", "Middle", "High" },
};

static const char *const LEVELS_CRIME[LANG_COUNT][4] = {
    { "Sicuro", "Bassa", "Moderata", "Pericolosa" },
    { "Safe", "Light", "Moderate", "Dangerous" },
};

static const char *const LEVELS_POLL[LANG_COUNT][4] = {
    { "Assente", "Moderato", "Alto", "Molto Alto" },
    { "None", "Moderate", "Heavy", "Very Heavy" },
};

static const char *const LEVELS_GROWTH[LANG_COUNT][4] = {
    { "In calo", "Stabile", "Lenta", "Rapida" },
    { "Declining", "Stable", "Slow", "Fast" },
};

static const char *const MESSAGES_IT[58] = {
    "",
    "Servono più zone residenziali.",
    "Servono più zone commerciali.",
    "Servono più zone industriali.",
    "La città richiede più strade.",
    "La rete ferroviaria è insufficiente.",
    "Costruisci una centrale elettrica!",
    "I cittadini chiedono uno stadio.",
    "L'industria richiede un porto.",
    "Il commercio richiede un aeroporto.",
    "Inquinamento molto elevato!",
    "Criminalità molto elevata!",
    "Segnalati frequenti ingorghi.",
    "I cittadini chiedono i Vigili del Fuoco.",
    "I cittadini chiedono una Centrale di Polizia.",
    "Blackout segnalati! Controlla la rete elettrica.",
    "I cittadini si lamentano: tasse troppo alte!",
    "Strade degradate: fondi insufficienti.",
    "Vigili del Fuoco sottofinanziati.",
    "Polizia sottofinanziata.",
    "ALLARME: Incendio segnalato!",
    "ALLARME: Un mostro gigante è stato avvistato!!",
    "ALLARME: Tornado in arrivo!!",
    "ALLARME: Forte terremoto segnalato!!!",
    "Un aereo è precipitato!",
    "Naufragio nel porto!",
    "Deragliamento ferroviario!",
    "Un elicottero è precipitato!",
    "Tasso di disoccupazione elevato.",
    "Casse vuote! La città è in bancarotta!",
    "ALLARME: Bombardamento incendiario!",
    "I cittadini chiedono più parchi verdi.",
    "Esplosione rilevata!",
    "Fondi insufficienti per costruire.",
    "Demolisci prima questa area.",
    "Traguardo: 2.000 abitanti (Paese)!",
    "Traguardo: 10.000 abitanti (Città)!",
    "Traguardo: 50.000 abitanti (Capitale)!",
    "Traguardo: 100.000 abitanti (Metropoli)!",
    "Traguardo: 500.000 abitanti (Megalopoli)!",
    "Carenza di energia: aggiungi una centrale.",
    "Traffico intenso segnalato.",
    "ALLARME: Alluvione in corso!!",
    "CRITICO: Fusione nucleare!!!",
    "Rivolte nelle strade!",
    "Nuova città fondata. Buon lavoro, Sindaco!",
    "Partita salvata caricata correttamente.",
    "Complimenti! Hai vinto lo scenario!",
    "Tempo scaduto: scenario non completato.",
    "Micropolis 360 - Edizione Xbox 360",
    "Scenario: Dullsville (1900) - Risveglia la cittadina!",
    "Scenario: San Francisco (1906) - Terremoto imminente!",
    "Scenario: Hamburg (1944) - Emergenza incendi!",
    "Scenario: Bern (1965) - Risolvi il traffico!",
    "Scenario: Tokyo (1957) - Attacco del Mostro!",
    "Scenario: Detroit (1972) - Crisi criminalità!",
    "Scenario: Boston (2010) - Rischio nucleare!",
    "Scenario: Rio de Janeiro (2047) - Alluvioni!",
};

static const char *const MESSAGES_EN[58] = {
    "",
    "More residential zones needed.",
    "More commercial zones needed.",
    "More industrial zones needed.",
    "More roads required.",
    "Inadequate rail system.",
    "Build a Power Plant!",
    "Residents demand a Stadium.",
    "Industry requires a Seaport.",
    "Commerce requires an Airport.",
    "Pollution is very high!",
    "Crime is very high!",
    "Frequent traffic jams reported.",
    "Citizens demand a Fire Station.",
    "Citizens demand a Police Station.",
    "Blackouts reported! Check the power map.",
    "Citizens upset: tax rate is too high!",
    "Roads deteriorating: increase funding.",
    "Fire departments need funding.",
    "Police departments need funding.",
    "ALERT: Fire reported!",
    "ALERT: A giant monster has been sighted!!",
    "ALERT: Tornado reported!!",
    "ALERT: Major earthquake reported!!!",
    "A plane has crashed!",
    "Shipwreck reported!",
    "A train crashed!",
    "A helicopter crashed!",
    "Unemployment rate is high.",
    "YOUR CITY HAS GONE BROKE!",
    "ALERT: Firebombing reported!",
    "Citizens ask for more parks.",
    "Explosion detected!",
    "Insufficient funds to build that.",
    "Area must be bulldozed first.",
    "Milestone: 2,000 citizens (Town)!",
    "Milestone: 10,000 citizens (City)!",
    "Milestone: 50,000 citizens (Capital)!",
    "Milestone: 100,000 citizens (Metropolis)!",
    "Milestone: 500,000 citizens (Megalopolis)!",
    "Brownouts: build another Power Plant.",
    "Heavy traffic reported.",
    "ALERT: Flooding reported!!",
    "CRITICAL: Nuclear Meltdown!!!",
    "They're rioting in the streets!",
    "New city founded. Good luck, Mayor!",
    "Saved city restored successfully.",
    "Congratulations! You won the scenario!",
    "Time expired: scenario lost.",
    "Micropolis 360 - Xbox 360 Edition",
    "Scenario: Dullsville (1900) - Wake up this sleepy town!",
    "Scenario: San Francisco (1906) - Quake incoming!",
    "Scenario: Hamburg (1944) - Firebomb emergency!",
    "Scenario: Bern (1965) - Fix severe traffic!",
    "Scenario: Tokyo (1957) - Monster attack!",
    "Scenario: Detroit (1972) - Crime crisis!",
    "Scenario: Boston (2010) - Nuclear emergency!",
    "Scenario: Rio de Janeiro (2047) - Rising floods!",
};

static const char *const SCEN_DESCS_IT[9] = {
    "",
    "1900 • Risveglia la noiosa cittadina in 30 anni.",
    "1906 • Ricostruisci dopo il grande terremoto.",
    "1944 • Domina gli incendi e rilancia la città.",
    "1965 • Elimina la congestione stradale.",
    "1957 • Sopravvivi all'attacco del mostro.",
    "1972 • Ripristina sicurezza e industria.",
    "2010 • Gestisci l'emergenza nucleare.",
    "2047 • Salva la costa dalle alluvioni.",
};

static const char *const SCEN_DESCS_EN[9] = {
    "",
    "1900 • Grow this sleepy town in 30 years.",
    "1906 • Rebuild after the major earthquake.",
    "1944 • Contain fires and restore the city.",
    "1965 • Solve severe traffic congestion.",
    "1957 • Survive a monster attack.",
    "1972 • Turn around soaring crime rates.",
    "2010 • Contain a nuclear meltdown crisis.",
    "2047 • Protect the coast from flooding.",
};

const char *loc_str(Language lang, StringId id) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (id < 0 || id >= STR_COUNT) return "";
#ifdef PSP_BUILD
    switch (id) {
    case STR_TITLE_SUBTITLE: return (l == LANG_EN) ? "HD 3D Edition for Sony PSP" : "Edizione HD 3D per Sony PSP";
    case STR_BUDGET_HINT:    return (l == LANG_EN) ? "Up/Down select  •  L/R adjust  •  X apply  •  O close" : "Su/Giù seleziona  •  Sx/Dx regola  •  X applica  •  O chiudi";
    case STR_NEW_REGEN:      return (l == LANG_EN) ? "[]: New Terrain" : "[]: Rigenera Mappa";
    case STR_NEW_START:      return (l == LANG_EN) ? "X: Found City" : "X: Fonda Città";
    case STR_HINT_MAIN:      return (l == LANG_EN) ? "Analog Move  •  X Build  •  [] Query  •  L/R Tools  •  /\\ Drawer  •  SEL Cam  •  Start Menu" : "Analog Muovi  •  X Costruisci  •  [] Info  •  L/R Strumenti  •  /\\ Categorie  •  SEL Cam  •  Start Menu";
    case STR_HINT_MENU:      return (l == LANG_EN) ? "D-Pad Move  •  X Select  •  O Back" : "D-Pad Muovi  •  X Conferma  •  O Indietro";
    case STR_HINT_BACK:      return (l == LANG_EN) ? "O Back" : "O Indietro";
    default: break;
    }
#elif defined(_WIN32)
    if (id == STR_TITLE_SUBTITLE) return (l == LANG_EN) ? "HD 3D Edition for Windows x64" : "Edizione HD 3D per Windows x64";
#elif defined(LINUX_BUILD)
    if (id == STR_TITLE_SUBTITLE) return (l == LANG_EN) ? "HD 3D Edition for Linux x64" : "Edizione HD 3D per Linux x64";
#endif
    return STRINGS[l][id];
}

const char *loc_month(Language lang, int m) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (m < 0) m = 0;
    if (m > 11) m = 11;
    return MONTHS[l][m];
}

const char *loc_tool_name(Language lang, int tool_id) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (tool_id < 0 || tool_id >= 20) return "";
    return TOOL_NAMES[l][tool_id];
}

const char *loc_tool_desc(Language lang, int tool_id) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (tool_id < 0 || tool_id >= 20) return "";
    return TOOL_DESCS[l][tool_id];
}

const char *loc_city_class(Language lang, int cls) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (cls < 0) cls = 0;
    if (cls > 5) cls = 5;
    return CITY_CLASSES[l][cls];
}

const char *loc_problem_name(Language lang, int p) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (p < 0 || p > 6) return "";
    return PROBLEMS[l][p];
}

const char *loc_density_name(Language lang, int v) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (v < 0) v = 0;
    if (v > 3) v = 3;
    return LEVELS_DENSITY[l][v];
}

const char *loc_value_name(Language lang, int v) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (v < 0) v = 0;
    if (v > 3) v = 3;
    return LEVELS_VALUE[l][v];
}

const char *loc_crime_name(Language lang, int v) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (v < 0) v = 0;
    if (v > 3) v = 3;
    return LEVELS_CRIME[l][v];
}

const char *loc_poll_name(Language lang, int v) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (v < 0) v = 0;
    if (v > 3) v = 3;
    return LEVELS_POLL[l][v];
}

const char *loc_growth_name(Language lang, int v) {
    int l = (lang == LANG_EN) ? LANG_EN : LANG_IT;
    if (v < 0) v = 0;
    if (v > 3) v = 3;
    return LEVELS_GROWTH[l][v];
}

const char *loc_overlay_name(Language lang, int ovl) {
    static const StringId map[10] = {
        STR_OVL_NONE, STR_OVL_POWER, STR_OVL_POP, STR_OVL_VALUE, STR_OVL_CRIME,
        STR_OVL_POLLUTION, STR_OVL_TRAFFIC, STR_OVL_FIRE, STR_OVL_POLICE, STR_OVL_GROWTH
    };
    if (ovl < 0 || ovl >= 10) ovl = 0;
    return loc_str(lang, map[ovl]);
}

const char *loc_message(Language lang, int msg_num) {
    if (msg_num < 1 || msg_num > 57) return "";
    return (lang == LANG_EN) ? MESSAGES_EN[msg_num] : MESSAGES_IT[msg_num];
}

const char *loc_scenario_desc(Language lang, int scenario_id) {
    if (scenario_id < 1 || scenario_id > 8) return "";
    return (lang == LANG_EN) ? SCEN_DESCS_EN[scenario_id] : SCEN_DESCS_IT[scenario_id];
}

const char *loc_tile_kind_name(Language lang, int t) {
    bool en = (lang == LANG_EN);
    if (t == 0) return en ? "Clear Land" : "Terreno Libero";
    if (t >= 2 && t <= 20) return en ? "Water" : "Acqua";
    if (t >= 21 && t <= 43) return en ? "Forest / Park" : "Foresta / Parco";
    if (t >= 44 && t <= 47) return en ? "Rubble" : "Macerie";
    if (t >= 48 && t <= 51) return en ? "Flood" : "Alluvione";
    if (t >= 52 && t <= 55) return en ? "Radioactive" : "Radioattivo";
    if (t >= 56 && t <= 63) return en ? "Fire!" : "Incendio!";
    if (t >= 64 && t <= 207) return en ? "Road / Bridge" : "Strada / Ponte";
    if (t >= 208 && t <= 222) return en ? "Power Line" : "Linea Elettrica";
    if (t >= 224 && t <= 238) return en ? "Railroad" : "Ferrovia";
    if (t >= 240 && t <= 404) return en ? "Residential" : "Residenziale";
    if (t >= 405 && t <= 413) return en ? "Hospital" : "Ospedale";
    if (t >= 414 && t <= 422) return en ? "Church" : "Chiesa";
    if (t >= 423 && t <= 611) return en ? "Commercial" : "Commerciale";
    if (t >= 612 && t <= 692) return en ? "Industrial" : "Industriale";
    if (t >= 693 && t <= 708) return en ? "Seaport" : "Porto";
    if (t >= 709 && t <= 744) return en ? "Airport" : "Aeroporto";
    if (t >= 745 && t <= 760) return en ? "Coal Power Plant" : "Centrale a Carbone";
    if (t >= 761 && t <= 769) return en ? "Fire Station" : "Vigili del Fuoco";
    if (t >= 770 && t <= 778) return en ? "Police Station" : "Stazione Polizia";
    if (t >= 779 && t <= 810) return en ? "Stadium" : "Stadio";
    if (t >= 811 && t <= 826) return en ? "Nuclear Plant" : "Centrale Nucleare";
    if (t >= 828 && t <= 831) return en ? "Drawbridge" : "Ponte Mobile";
    if (t >= 832 && t <= 839) return en ? "Radar" : "Radar";
    if (t >= 840 && t <= 843) return en ? "Fountain" : "Fontana";
    if (t >= 932 && t <= 947) return en ? "Stadium Game" : "Partita allo Stadio";
    if (t >= 948 && t <= 951) return en ? "Bridge" : "Ponte";
    if (t >= 956 && t <= 1018) return en ? "Church" : "Chiesa";
    return en ? "City Tile" : "Cella Urbana";
}
