/*
 * ============================================================
 *  OSPF QUEST — Simulador Interativo de Roteamento OSPF
 *  Seminário de Redes — Engenharia de Computação
 * ============================================================
 *
 *  CONCEITOS OSPF ABORDADOS NO JOGO:
 *  1. Sistema Autônomo (AS) e Áreas OSPF (Backbone + Stub)
 *  2. Tipos de roteadores: Internal, ABR, ASBR, DR, BDR
 *  3. Mensagens OSPF: Hello, DBD, LSR, LSU, LSAck
 *  4. LSA (Link State Advertisement) e LSDB
 *  5. Algoritmo SPF / Dijkstra — menor caminho
 *  6. Custo de enlace (métrica OSPF = 100Mbps / bandwidth)
 *  7. Eleição de DR/BDR na rede multi-acesso
 *  8. Adjacência e estado de vizinhança (Full State)
 *
 *  COMO JOGAR:
 *  - Você é um "pacote" navegando pela rede OSPF
 *  - Clique em roteadores adjacentes para se mover
 *  - O Dijkstra em tempo real calcula e destaca o menor caminho
 *  - Cada fase ensina um conceito diferente de OSPF
 *  - Ao longo do caminho, tooltips explicam os elementos
 *
 *  COMPILAR:
 *    g++ ospf_game.cpp -o ospf_game $(pkg-config --cflags --libs sdl2 SDL2_ttf) -std=c++17
 *  EXECUTAR:
 *    ./ospf_game
 */

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <queue>
#include <set>
#include <algorithm>
#include <climits>
#include <sstream>
#include <functional>
#include <cmath>
#include <chrono>

// ─── Constantes de tela ───────────────────────────────────────────────
static const int SCREEN_W = 1280;
static const int SCREEN_H = 800;
static const int PANEL_W  = 320;   // painel lateral direito
static const int NET_W    = SCREEN_W - PANEL_W; // área da rede

// ─── Cores ────────────────────────────────────────────────────────────
struct Color { Uint8 r,g,b,a; };
static const Color C_BG         = {15,  20,  35,  255};
static const Color C_AREA0      = {20,  40,  70,  200};
static const Color C_AREA1      = {15,  55,  35,  180};
static const Color C_AREA2      = {55,  20,  55,  180};
static const Color C_LINK       = {80,  120, 160, 255};
static const Color C_SHORTEST   = {255, 220, 0,   255};
static const Color C_VISITED    = {0,   200, 100, 255};
static const Color C_PACKET     = {0,   230, 255, 255};
static const Color C_ROUTER_INT = {60,  130, 220, 255};
static const Color C_ROUTER_ABR = {220, 160, 0,   255};
static const Color C_ROUTER_ASB = {220, 60,  60,  255};
static const Color C_ROUTER_DR  = {60,  200, 120, 255};
static const Color C_ROUTER_BDR = {140, 200, 80,  255};
static const Color C_PANEL_BG   = {20,  25,  45,  255};
static const Color C_TEXT_MAIN  = {220, 230, 255, 255};
static const Color C_TEXT_DIM   = {120, 140, 180, 255};
static const Color C_TEXT_HIGH  = {255, 220, 0,   255};
static const Color C_TEXT_GREEN = {80,  220, 140, 255};
static const Color C_TEXT_RED   = {255, 100, 80,  255};
static const Color C_DEST       = {255, 80,  150, 255};
static const Color C_HOVER      = {255, 255, 255, 60 };
static const Color C_TOOLTIP_BG = {10,  15,  30,  230};
static const Color C_BUTTON     = {40,  80,  160, 255};
static const Color C_BUTTON_HOV = {60,  110, 210, 255};

// ─── Tipos de roteador ────────────────────────────────────────────────
enum RouterType { RT_INTERNAL, RT_ABR, RT_ASBR, RT_DR, RT_BDR };

static const char* routerTypeName(RouterType t) {
    switch(t) {
        case RT_INTERNAL: return "Internal Router";
        case RT_ABR:      return "ABR";
        case RT_ASBR:     return "ASBR";
        case RT_DR:       return "DR";
        case RT_BDR:      return "BDR";
    }
    return "?";
}

// ─── Estados de vizinhança OSPF ───────────────────────────────────────
enum OspfState { OS_DOWN, OS_INIT, OS_TWOWAY, OS_EXSTART, OS_EXCHANGE, OS_LOADING, OS_FULL };
static const char* ospfStateName(OspfState s) {
    const char* names[] = {"Down","Init","2-Way","ExStart","Exchange","Loading","Full"};
    return names[(int)s];
}

// ─── Estruturas ───────────────────────────────────────────────────────
struct Router {
    int   id;
    float x, y;
    RouterType type;
    int   area;          // 0 = backbone, 1,2 = stub areas
    int   priority;      // para eleição DR/BDR
    std::string name;
    std::string ip;
    std::string desc;    // descrição educativa
    bool  isDestination = false;
    bool  visited       = false; // marcado pelo Dijkstra para visualização
    OspfState neighborState = OS_FULL;
};

struct Link {
    int from, to;
    int cost;       // métrica OSPF
    int bandwidth;  // Mbps
    bool isActive;
    std::string type; // "p2p", "broadcast", "stub"
};

// ─── Fase do jogo ─────────────────────────────────────────────────────
struct GamePhase {
    std::string title;
    std::string objective;
    std::vector<std::string> concepts; // conceitos OSPF ilustrados
    int startRouter;
    int destRouter;
};

// ─── Tooltip ─────────────────────────────────────────────────────────
struct Tooltip {
    std::string title;
    std::vector<std::string> lines;
    bool active = false;
    float x = 0, y = 0;
};

// ─── Mensagem flutuante ───────────────────────────────────────────────
struct FloatMsg {
    std::string text;
    float x, y;
    float alpha;
    float vy;
    Color color;
    FloatMsg(const std::string& t, float px, float py, Color c)
        : text(t), x(px), y(py), alpha(255), vy(-0.8f), color(c) {}
};

// ─── Pacote animado ───────────────────────────────────────────────────
struct PacketAnim {
    float x, y;
    float tx, ty;    // destino da animação
    bool  moving = false;
    float speed  = 4.0f;
    int   targetRouter = -1;
};

// ─── Classe principal do jogo ─────────────────────────────────────────
class OSPFGame {
public:
    SDL_Window*   window   = nullptr;
    SDL_Renderer* renderer = nullptr;
    TTF_Font* fontBig    = nullptr;
    TTF_Font* fontMed    = nullptr;
    TTF_Font* fontSmall  = nullptr;
    TTF_Font* fontTiny   = nullptr;

    bool running = true;

    // Rede
    std::vector<Router> routers;
    std::vector<Link>   links;

    // Estado do jogo
    int  currentRouter = 0;
    int  destRouter    = -1;
    int  hoveredRouter = -1;
    int  currentPhase  = 0;
    bool phaseComplete = false;
    bool showLSDB      = false;
    bool showSPFSteps  = false;

    // Dijkstra
    std::vector<int> dijkstraDist;
    std::vector<int> dijkstraPrev;
    std::vector<int> shortestPath;  // caminho atual até destino

    // Tooltip
    Tooltip tooltip;

    // Mensagens flutuantes
    std::vector<FloatMsg> floatMsgs;

    // Animação do pacote
    PacketAnim packet;

    // Passos SPF para visualização
    std::vector<std::pair<int,int>> spfSteps; // (router, cost)
    int spfStepIdx = 0;

    // Contadores
    int score = 0;
    int hopsUsed = 0;
    int optimalHops = 0;

    // Fases do jogo
    std::vector<GamePhase> phases;

    // Log de mensagens OSPF
    std::vector<std::string> ospfLog;
    int ospfLogScroll = 0;

    // Botões
    struct Button {
        SDL_Rect rect;
        std::string label;
        std::function<void()> action;
        bool hovered = false;
    };
    std::vector<Button> buttons;

    // Animação de clock
    Uint32 tickStart = 0;
    Uint32 ticks     = 0;

    // ─── Inicialização ────────────────────────────────────────────────
    bool init() {
        if (SDL_Init(SDL_INIT_VIDEO) < 0) { 
            std::cerr << "SDL Error: " << SDL_GetError() << "\n"; 
            return false; 
        }
        if (TTF_Init() < 0) { 
            std::cerr << "TTF Error: " << TTF_GetError() << "\n"; 
            return false; 
        }

        window = SDL_CreateWindow(
            "OSPF Quest — Simulador de Roteamento OSPF",
            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            SCREEN_W, SCREEN_H, SDL_WINDOW_SHOWN
        );
        if (!window) return false;

        renderer = SDL_CreateRenderer(window, -1, 
            SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!renderer) return false;

        // Carregar fontes
        const char* fontPath = "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf";
        const char* fontBoldPath = "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf";
        const char* fontMonoPath = "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf";

        fontBig   = TTF_OpenFont(fontBoldPath, 22);
        fontMed   = TTF_OpenFont(fontBoldPath, 16);
        fontSmall = TTF_OpenFont(fontPath, 14);
        fontTiny  = TTF_OpenFont(fontMonoPath, 12);

        if (!fontBig || !fontMed || !fontSmall || !fontTiny) {
            std::cerr << "Font Error: " << TTF_GetError() << "\n";
            return false;
        }

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        tickStart = SDL_GetTicks();

        buildNetwork();
        buildPhases();
        setupPhase(0);
        setupButtons();

        return true;
    }

    // ─── Construção da rede OSPF ──────────────────────────────────────
    // Topologia: AS com 3 áreas
    //   Área 0 (Backbone): R1, R2, R3, R4
    //   Área 1 (Stub):     R5, R6, R7
    //   Área 2 (Stub):     R8, R9, R10
    //   ASBR:              R11 (conecta a AS externo)
    void buildNetwork() {
        // ── Área 0 – Backbone ──────────────────────────────────────
        // R1: DR da rede broadcast backbone
        routers.push_back({0, 280, 320, RT_DR,       0, 128, "R1",  "10.0.0.1",
            "DR (Designated Router) da Área Backbone.\n"
            "Eleito pelo maior Router Priority (128).\n"
            "Centraliza o flood de LSAs na rede\n"
            "multi-acesso (broadcast). Todos os outros\n"
            "roteadores formam adjacência FULL com ele."});
        // R2: BDR (backup do DR)
        routers.push_back({1, 440, 220, RT_BDR,      0,  64, "R2",  "10.0.0.2",
            "BDR (Backup Designated Router).\n"
            "Eleito como backup para o DR.\n"
            "Monitora o DR e assume suas funções\n"
            "caso ele falhe (sem reeleição imediata).\n"
            "Priority = 64 (segundo maior na área)."});
        // R3: Internal da backbone
        routers.push_back({2, 460, 380, RT_INTERNAL, 0,   1, "R3",  "10.0.0.3",
            "Internal Router (Área 0).\n"
            "Possui todas as interfaces na mesma\n"
            "área OSPF. Mantém uma única LSDB.\n"
            "Forma adjacência FULL com DR e BDR.\n"
            "Priority = 1 (não elegível a DR)."});
        // R4: ABR conectando Área 0 e Área 2
        routers.push_back({3, 320, 460, RT_ABR,      0,  32, "R4",  "10.0.0.4",
            "ABR (Area Border Router).\n"
            "Conecta a Área Backbone (0) com a\n"
            "Área 2. Mantém LSDBs separadas para\n"
            "cada área. Gera Summary-LSAs (Tipo 3)\n"
            "para anunciar rotas entre áreas."});
        // ── Área 1 – Stub Area ─────────────────────────────────────
        // R5: ABR conectando Área 0 e Área 1
        routers.push_back({4, 155, 210, RT_ABR,      0,  32, "R5",  "10.1.0.1",
            "ABR da Área 1 (Stub Area).\n"
            "Conecta backbone com a área stub.\n"
            "Não propaga AS-External LSAs (Tipo 5)\n"
            "para dentro da área stub.\n"
            "Injeta rota padrão (0.0.0.0/0) na área."});
        routers.push_back({5, 90,  310, RT_INTERNAL, 1,   1, "R6",  "10.1.0.2",
            "Internal Router — Área 1 (Stub).\n"
            "Área Stub: não recebe LSAs externos.\n"
            "Usa rota padrão injetada pelo ABR.\n"
            "Reduz tamanho da LSDB (menos LSAs).\n"
            "Indicado para áreas com único ponto\n"
            "de saída."});
        routers.push_back({6, 100, 430, RT_INTERNAL, 1,   1, "R7",  "10.1.0.3",
            "Internal Router — Área 1 (Stub).\n"
            "Forma adjacência FULL com R6 e R5.\n"
            "Processo Hello: envia Hello packets\n"
            "a cada 10s (rede broadcast) para\n"
            "descobrir e manter vizinhos OSPF."});
        // ── Área 2 – Stub Area ─────────────────────────────────────
        routers.push_back({7, 390, 580, RT_INTERNAL, 2,   1, "R8",  "10.2.0.1",
            "Internal Router — Área 2 (Stub).\n"
            "Recebe Summary LSAs do ABR (R4).\n"
            "Roda SPF localmente para calcular\n"
            "o menor caminho dentro da área."});
        routers.push_back({8, 530, 540, RT_INTERNAL, 2,   1, "R9",  "10.2.0.2",
            "Internal Router — Área 2.\n"
            "Custo OSPF = 100 / Bandwidth(Mbps).\n"
            "Link 10Mbps → custo 10\n"
            "Link 100Mbps → custo 1\n"
            "Link 1Gbps → custo padrão 1 (mínimo)."});
        routers.push_back({9, 590, 430, RT_INTERNAL, 2,   1, "R10", "10.2.0.3",
            "Internal Router — Área 2.\n"
            "Adjacência: após troca de Hello,\n"
            "passa pelos estados: Init → 2-Way\n"
            "→ ExStart → Exchange → Loading\n"
            "→ FULL (adjacência completa)."});
        // ── ASBR ──────────────────────────────────────────────────
        routers.push_back({10, 600, 280, RT_ASBR,   0,   8, "R11", "10.0.0.11",
            "ASBR (AS Boundary Router).\n"
            "Conecta o AS OSPF a redes externas\n"
            "(ex: BGP, RIP, rotas estáticas).\n"
            "Gera AS-External LSAs (Tipo 5) que\n"
            "são propagados por toda a AS OSPF\n"
            "(exceto em áreas stub/NSSA)."});

        // ─── Links (custo OSPF = 100 / bw_Mbps, mínimo 1) ────────────
        // custo = max(1, 100/bw)
        // Backbone links
        links.push_back({0, 1, 1,  1000, true, "broadcast"});  // R1-R2:  1Gbps custo 1
        links.push_back({0, 2, 4,    25, true, "broadcast"});   // R1-R3: 25Mbps custo 4
        links.push_back({0, 3, 2,    50, true, "broadcast"});   // R1-R4: 50Mbps custo 2
        links.push_back({1, 2, 5,    20, true, "broadcast"});   // R2-R3: 20Mbps custo 5
        links.push_back({1, 10, 1, 1000, true, "p2p"});         // R2-R11: 1Gbps custo 1
        links.push_back({2, 3, 3,    33, true, "broadcast"});   // R3-R4: 33Mbps custo 3
        links.push_back({2, 9, 2,    50, true, "p2p"});         // R3-R10: 50Mbps custo 2
        links.push_back({3, 7, 6,    16, true, "p2p"});         // R4-R8:  16Mbps custo 6
        links.push_back({3, 8, 4,    25, true, "p2p"});         // R4-R9:  25Mbps custo 4
        // R1 (DR backbone) — ABR Área 1
        links.push_back({0, 4, 2,    50, true, "broadcast"});   // R1-R5: 50Mbps custo 2
        // Área 1 links
        links.push_back({4, 5, 8,    12, true, "broadcast"});   // R5-R6: 12Mbps custo 8
        links.push_back({4, 6, 10,   10, true, "broadcast"});   // R5-R7: 10Mbps custo 10
        links.push_back({5, 6, 3,    33, true, "p2p"});         // R6-R7: 33Mbps custo 3
        // Área 2 links
        links.push_back({7, 8, 5,    20, true, "p2p"});         // R8-R9: 20Mbps custo 5
        links.push_back({8, 9, 2,    50, true, "p2p"});         // R9-R10: 50Mbps custo 2
        links.push_back({9, 10, 1, 1000, true, "p2p"});         // R10-R11: 1Gbps custo 1
    }

    // ─── Fases ────────────────────────────────────────────────────────
    void buildPhases() {
        phases.push_back({
            "Fase 1 — Hello & Vizinhança",
            "Você é um pacote em R7 (Área 1 Stub).\nChegue até R6 usando o menor caminho.\nObserve o processo de descoberta de vizinhos.",
            {"Hello Packets", "Adjacência OSPF", "Áreas Stub", "DR/BDR"},
            6, 5
        });
        phases.push_back({
            "Fase 2 — SPF / Dijkstra",
            "Saia da Área 1 e atravesse o Backbone.\nChegue ao ABR R4 pelo menor custo total.",
            {"Algoritmo Dijkstra", "Custo de Enlace", "LSDB", "Inundação LSA"},
            5, 3
        });
        phases.push_back({
            "Fase 3 — Inter-área e ASBR",
            "Atravesse o Backbone e chegue ao ASBR R11.\nConheça os tipos de LSA e roteamento externo.",
            {"ABR & Summary LSA", "ASBR & External LSA", "Tipos de LSA", "AS Boundary"},
            7, 10
        });
        phases.push_back({
            "Fase 4 — Caminho Ótimo Completo",
            "De R7 até R11 pelo menor custo total.\nUse o mapa mental do OSPF para navegar!",
            {"Roteamento Completo", "SPF Global", "Métricas", "Todos os tipos de roteador"},
            6, 10
        });
    }

    // ─── Setup de uma fase ────────────────────────────────────────────
    void setupPhase(int phaseIdx) {
        currentPhase = phaseIdx;
        phaseComplete = false;
        hopsUsed = 0;

        // Reset marcações
        for (auto& r : routers) r.visited = false;

        currentRouter = phases[phaseIdx].startRouter;
        destRouter    = phases[phaseIdx].destRouter;
        routers[destRouter].isDestination = true;

        // Posiciona o pacote
        packet.x = routers[currentRouter].x;
        packet.y = routers[currentRouter].y;
        packet.moving = false;
        packet.targetRouter = currentRouter;

        // Calcula Dijkstra
        runDijkstra(currentRouter);

        // Reconstrói caminho
        buildShortestPath();

        // Log OSPF
        ospfLog.clear();
        addOspfLog("=== " + phases[phaseIdx].title + " ===");
        addOspfLog("Fase iniciada: pacote em " + routers[currentRouter].name);
        addOspfLog("Destino: " + routers[destRouter].name);
        addOspfLog("[Hello] Enviando Hello packets...");
        addOspfLog("[Hello] Descobrindo vizinhos OSPF");
        addOspfLog("[DBD] Troca de Database Description");
        addOspfLog("[LSR] Enviando Link State Request");
        addOspfLog("[LSU] Recebendo Link State Update");
        addOspfLog("[LSAck] Acknowledgement enviado");
        addOspfLog("[SPF] Executando algoritmo Dijkstra");
        addOspfLog("[SPF] Menor caminho calculado. Custo: " + 
            std::to_string(dijkstraDist[destRouter]));

        optimalHops = (int)shortestPath.size() - 1;
        score = 0;

        routers[currentRouter].visited = true;
        addFloatMsg("Fase " + std::to_string(phaseIdx+1) + " iniciada!", 
            routers[currentRouter].x, routers[currentRouter].y - 40,
            C_TEXT_HIGH);
    }

    // ─── Dijkstra ─────────────────────────────────────────────────────
    void runDijkstra(int src) {
        int n = (int)routers.size();
        dijkstraDist.assign(n, INT_MAX);
        dijkstraPrev.assign(n, -1);
        dijkstraDist[src] = 0;

        // min-heap: (dist, node)
        std::priority_queue<std::pair<int,int>,
                            std::vector<std::pair<int,int>>,
                            std::greater<>> pq;
        pq.push({0, src});

        spfSteps.clear();
        spfSteps.push_back({src, 0});

        while (!pq.empty()) {
            auto [d, u] = pq.top(); pq.pop();
            if (d > dijkstraDist[u]) continue;

            for (auto& lk : links) {
                int v = -1;
                if (lk.from == u && lk.isActive) v = lk.to;
                else if (lk.to == u && lk.isActive) v = lk.from;
                if (v < 0) continue;

                int nd = dijkstraDist[u] + lk.cost;
                if (nd < dijkstraDist[v]) {
                    dijkstraDist[v] = nd;
                    dijkstraPrev[v] = u;
                    pq.push({nd, v});
                    spfSteps.push_back({v, nd});
                }
            }
        }
        spfStepIdx = (int)spfSteps.size(); // mostrar tudo de uma vez
    }

    void buildShortestPath() {
        shortestPath.clear();
        if (destRouter < 0) return;
        int cur = destRouter;
        while (cur != -1) {
            shortestPath.push_back(cur);
            cur = dijkstraPrev[cur];
        }
        std::reverse(shortestPath.begin(), shortestPath.end());
    }

    // ─── Botões da interface ──────────────────────────────────────────
    void setupButtons() {
        buttons.clear();
        int bx = NET_W + 10;
        int by = SCREEN_H - 160;

        buttons.push_back({{bx, by,      140, 36}, "LSDB",
            [this]{ showLSDB = !showLSDB; showSPFSteps = false; }});
        buttons.push_back({{bx+150, by,  140, 36}, "SPF Steps",
            [this]{ showSPFSteps = !showSPFSteps; showLSDB = false; }});
        buttons.push_back({{bx, by+50,   140, 36}, "Próxima Fase",
            [this]{
                if (currentPhase + 1 < (int)phases.size())
                    setupPhase(currentPhase + 1);
            }});
        buttons.push_back({{bx+150, by+50, 140, 36}, "Reiniciar",
            [this]{ setupPhase(currentPhase); }});
    }

    // ─── Log OSPF ─────────────────────────────────────────────────────
    void addOspfLog(const std::string& msg) {
        ospfLog.push_back(msg);
        if ((int)ospfLog.size() > 50) ospfLog.erase(ospfLog.begin());
        ospfLogScroll = std::max(0, (int)ospfLog.size() - 8);
    }

    // ─── Mensagens flutuantes ─────────────────────────────────────────
    void addFloatMsg(const std::string& text, float x, float y, Color c) {
        floatMsgs.push_back(FloatMsg(text, x, y, c));
    }

    // ─── Movimento do pacote ──────────────────────────────────────────
    bool canMove(int from, int to) {
        for (auto& lk : links) {
            if (!lk.isActive) continue;
            if ((lk.from == from && lk.to == to) ||
                (lk.to == from && lk.from == to))
                return true;
        }
        return false;
    }

    void movePacketTo(int routerIdx) {
        if (packet.moving) return;
        if (!canMove(currentRouter, routerIdx)) {
            addFloatMsg("Sem link direto!", 
                routers[routerIdx].x, routers[routerIdx].y - 30, C_TEXT_RED);
            return;
        }

        // Verifica se é na fase o movimento correto (bonus)
        bool onShortest = false;
        for (int i = 0; i + 1 < (int)shortestPath.size(); i++) {
            if (shortestPath[i] == currentRouter && shortestPath[i+1] == routerIdx) {
                onShortest = true;
                break;
            }
        }

        // Mensagens OSPF ao mover
        addOspfLog("[Fwd] " + routers[currentRouter].name + " → " +
            routers[routerIdx].name);

        // Custo do link usado
        int linkCost = 0;
        for (auto& lk : links) {
            if ((lk.from == currentRouter && lk.to == routerIdx) ||
                (lk.to == currentRouter && lk.from == routerIdx)) {
                linkCost = lk.cost;
                break;
            }
        }

        // Inicia animação
        packet.tx = routers[routerIdx].x;
        packet.ty = routers[routerIdx].y;
        packet.moving = true;
        packet.targetRouter = routerIdx;

        hopsUsed++;

        if (onShortest) {
            score += 100;
            addFloatMsg("+100 pts (caminho ótimo!)",
                routers[routerIdx].x, routers[routerIdx].y - 50, C_TEXT_GREEN);
        } else {
            score += 20;
            addFloatMsg("Custo: " + std::to_string(linkCost),
                routers[routerIdx].x, routers[routerIdx].y - 50, C_TEXT_DIM);
        }

        addFloatMsg("LSA Tipo 1 propagado",
            routers[currentRouter].x + 20, routers[currentRouter].y - 20,
            C_TEXT_DIM);
    }

    // ─── Evento de clique ─────────────────────────────────────────────
    void handleClick(int mx, int my) {
        // Verifica botões
        for (auto& btn : buttons) {
            if (mx >= btn.rect.x && mx <= btn.rect.x + btn.rect.w &&
                my >= btn.rect.y && my <= btn.rect.y + btn.rect.h) {
                btn.action();
                return;
            }
        }

        if (mx >= NET_W) return; // clique no painel
        if (packet.moving) return;

        // Clique em roteador
        for (int i = 0; i < (int)routers.size(); i++) {
            float dx = mx - routers[i].x;
            float dy = my - routers[i].y;
            if (dx*dx + dy*dy < 22*22) {
                if (i == currentRouter) {
                    // Mostra tooltip
                    tooltip.title = routers[i].name + " (" + routerTypeName(routers[i].type) + ")";
                    tooltip.lines.clear();
                    // Divide o desc em linhas
                    std::istringstream ss(routers[i].desc);
                    std::string line;
                    while (std::getline(ss, line, '\n'))
                        tooltip.lines.push_back(line);
                    tooltip.lines.push_back("IP: " + routers[i].ip);
                    tooltip.lines.push_back("Área: " + std::to_string(routers[i].area));
                    tooltip.lines.push_back("Estado vizinho: " + 
                        std::string(ospfStateName(routers[i].neighborState)));
                    tooltip.lines.push_back("Dist SPF: " + 
                        std::to_string(dijkstraDist[i]));
                    tooltip.active = true;
                    tooltip.x = mx + 10;
                    tooltip.y = my - 10;
                    return;
                } else {
                    tooltip.active = false;
                    movePacketTo(i);
                    return;
                }
            }
        }
        tooltip.active = false;
    }

    // ─── Update ───────────────────────────────────────────────────────
    void update() {
        ticks = SDL_GetTicks() - tickStart;

        // Animação do pacote
        if (packet.moving) {
            float dx = packet.tx - packet.x;
            float dy = packet.ty - packet.y;
            float dist = std::sqrt(dx*dx + dy*dy);
            if (dist < packet.speed + 1.0f) {
                packet.x = packet.tx;
                packet.y = packet.ty;
                packet.moving = false;
                currentRouter = packet.targetRouter;
                routers[currentRouter].visited = true;

                // Recalcula Dijkstra a partir do novo roteador
                runDijkstra(currentRouter);
                buildShortestPath();

                // Chegou ao destino?
                if (currentRouter == destRouter && !phaseComplete) {
                    phaseComplete = true;
                    int bonus = std::max(0, (optimalHops - hopsUsed + 1)) * 200;
                    score += 500 + bonus;
                    addOspfLog("[OK] Pacote entregue com sucesso!");
                    addOspfLog("[Score] +" + std::to_string(500 + bonus) + " pts");
                    addFloatMsg("PACOTE ENTREGUE! +" + std::to_string(500+bonus) + " pts",
                        routers[currentRouter].x,
                        routers[currentRouter].y - 60,
                        C_TEXT_HIGH);
                }
            } else {
                packet.x += (dx / dist) * packet.speed;
                packet.y += (dy / dist) * packet.speed;
            }
        }

        // Atualiza mensagens flutuantes
        for (auto& fm : floatMsgs) {
            fm.y   += fm.vy;
            fm.alpha -= 2.5f;
        }
        floatMsgs.erase(
            std::remove_if(floatMsgs.begin(), floatMsgs.end(),
                [](const FloatMsg& f){ return f.alpha <= 0; }),
            floatMsgs.end()
        );

        // Detecta hover em roteadores
        int mx, my;
        SDL_GetMouseState(&mx, &my);
        hoveredRouter = -1;
        for (int i = 0; i < (int)routers.size(); i++) {
            float dx = mx - routers[i].x;
            float dy = my - routers[i].y;
            if (dx*dx + dy*dy < 26*26) { hoveredRouter = i; break; }
        }

        // Hover em botões
        for (auto& btn : buttons) {
            btn.hovered = (mx >= btn.rect.x && mx <= btn.rect.x + btn.rect.w &&
                           my >= btn.rect.y && my <= btn.rect.y + btn.rect.h);
        }
    }

    // ─── Rendering ────────────────────────────────────────────────────
    void setColor(Color c) {
        SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
    }

    void fillRect(int x, int y, int w, int h, Color c) {
        setColor(c);
        SDL_Rect r = {x, y, w, h};
        SDL_RenderFillRect(renderer, &r);
    }

    void drawRect(int x, int y, int w, int h, Color c) {
        setColor(c);
        SDL_Rect r = {x, y, w, h};
        SDL_RenderDrawRect(renderer, &r);
    }

    void drawText(const std::string& text, int x, int y, 
                  TTF_Font* font, Color c, bool centered = false) {
        if (text.empty()) return;
        SDL_Color sc = {c.r, c.g, c.b, c.a};
        SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), sc);
        if (!surf) return;
        SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
        SDL_Rect dst = {x, y, surf->w, surf->h};
        if (centered) dst.x -= surf->w / 2;
        SDL_FreeSurface(surf);
        if (!tex) return;
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }

    void drawLine(float x1, float y1, float x2, float y2, Color c, int thick = 1) {
        SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
        for (int t = -(thick/2); t <= thick/2; t++) {
            // Verifica se é mais horizontal ou vertical
            float dx = x2 - x1, dy = y2 - y1;
            if (std::abs(dx) > std::abs(dy))
                SDL_RenderDrawLine(renderer, (int)x1, (int)y1+t, (int)x2, (int)y2+t);
            else
                SDL_RenderDrawLine(renderer, (int)x1+t, (int)y1, (int)x2+t, (int)y2);
        }
    }

    void drawCircle(int cx, int cy, int r, Color c, bool filled = false) {
        SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
        if (filled) {
            for (int dy = -r; dy <= r; dy++) {
                int dx = (int)std::sqrt((float)(r*r - dy*dy));
                SDL_RenderDrawLine(renderer, cx-dx, cy+dy, cx+dx, cy+dy);
            }
        } else {
            int x = r, y = 0, err = 0;
            while (x >= y) {
                SDL_RenderDrawPoint(renderer, cx+x, cy+y);
                SDL_RenderDrawPoint(renderer, cx+y, cy+x);
                SDL_RenderDrawPoint(renderer, cx-y, cy+x);
                SDL_RenderDrawPoint(renderer, cx-x, cy+y);
                SDL_RenderDrawPoint(renderer, cx-x, cy-y);
                SDL_RenderDrawPoint(renderer, cx-y, cy-x);
                SDL_RenderDrawPoint(renderer, cx+y, cy-x);
                SDL_RenderDrawPoint(renderer, cx+x, cy-y);
                y++;
                if (err <= 0) err += 2*y+1;
                if (err > 0) { x--; err -= 2*x+1; }
            }
        }
    }

    // ─── Renderiza áreas OSPF ─────────────────────────────────────────
    void drawAreas() {
        // Área 0 – Backbone (fundo azul escuro, grande)
        {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            setColor(C_AREA0);
            SDL_Rect r = {110, 145, 560, 310};
            SDL_RenderFillRect(renderer, &r);
            setColor({40, 80, 140, 120});
            SDL_RenderDrawRect(renderer, &r);
            drawText("Área 0 — Backbone", 120, 150, fontMed, {100, 160, 255, 200});
        }
        // Área 1 – Stub (fundo verde escuro, esquerda)
        {
            setColor(C_AREA1);
            SDL_Rect r = {55, 165, 160, 310};
            SDL_RenderFillRect(renderer, &r);
            setColor({60, 150, 80, 120});
            SDL_RenderDrawRect(renderer, &r);
            drawText("Área 1 — Stub", 60, 168, fontSmall, {80, 200, 120, 200});
        }
        // Área 2 – Stub (fundo roxo escuro, baixo-direita)
        {
            setColor(C_AREA2);
            SDL_Rect r = {345, 460, 300, 170};
            SDL_RenderFillRect(renderer, &r);
            setColor({140, 60, 140, 120});
            SDL_RenderDrawRect(renderer, &r);
            drawText("Área 2 — Stub", 350, 462, fontSmall, {200, 120, 200, 200});
        }
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    }

    // ─── Renderiza links ──────────────────────────────────────────────
    void drawLinks() {
        // Conjunto de links no menor caminho
        std::set<std::pair<int,int>> spLinks;
        for (int i = 0; i + 1 < (int)shortestPath.size(); i++) {
            int a = shortestPath[i], b = shortestPath[i+1];
            spLinks.insert({std::min(a,b), std::max(a,b)});
        }

        for (auto& lk : links) {
            if (!lk.isActive) continue;
            Router& ra = routers[lk.from];
            Router& rb = routers[lk.to];

            // Cor do link
            bool onSP = spLinks.count({std::min(lk.from,lk.to), 
                                       std::max(lk.from,lk.to)}) > 0;
            bool bothVisited = ra.visited && rb.visited;

            Color lc = C_LINK;
            int thick = 1;
            if (onSP)        { lc = C_SHORTEST; thick = 3; }
            else if (bothVisited) { lc = C_VISITED; thick = 2; }

            drawLine(ra.x, ra.y, rb.x, rb.y, lc, thick);

            // Custo no meio do link
            float mx2 = (ra.x + rb.x) / 2.0f;
            float my2 = (ra.y + rb.y) / 2.0f;
            // Fundo pequeno para o custo
            Color costBg = {10, 15, 30, 200};
            fillRect((int)mx2 - 12, (int)my2 - 8, 26, 16, costBg);
            Color costCol = onSP ? C_TEXT_HIGH : C_TEXT_DIM;
            drawText(std::to_string(lk.cost), (int)mx2, (int)my2 - 7, 
                     fontTiny, costCol, true);

            // Indicador de tipo de link (ícone pequeno)
            if (lk.type == "p2p") {
                // Seta dupla pontinhos
            } else {
                // Broadcast: pequeno "B"
                drawText("B", (int)mx2 + 8, (int)my2 - 14, fontTiny, {120,180,120,180}, false);
            }
        }
    }

    // ─── Cor do roteador por tipo ─────────────────────────────────────
    Color routerColor(RouterType t) {
        switch(t) {
            case RT_INTERNAL: return C_ROUTER_INT;
            case RT_ABR:      return C_ROUTER_ABR;
            case RT_ASBR:     return C_ROUTER_ASB;
            case RT_DR:       return C_ROUTER_DR;
            case RT_BDR:      return C_ROUTER_BDR;
        }
        return C_ROUTER_INT;
    }

    // ─── Renderiza roteadores ─────────────────────────────────────────
    void drawRouters() {
        for (int i = 0; i < (int)routers.size(); i++) {
            auto& r = routers[i];
            Color rc = routerColor(r.type);
            int cx = (int)r.x, cy = (int)r.y;

            bool isCurrent = (i == currentRouter);
            bool isDest    = r.isDestination && i == destRouter;
            bool isHovered = (i == hoveredRouter);
            bool onPath    = false;
            for (int p : shortestPath) if (p == i) { onPath = true; break; }

            // Anel de destino pulsante
            if (isDest) {
                float pulse = 0.5f + 0.5f * std::sin(ticks * 0.005f);
                int pr = (int)(28 + 6 * pulse);
                Color dc = {(Uint8)(255), (Uint8)(80), (Uint8)(150), (Uint8)(180)};
                drawCircle(cx, cy, pr, dc, false);
                drawCircle(cx, cy, pr+2, {200, 60, 120, 80}, false);
            }

            // Anel do caminho mais curto
            if (onPath && !isCurrent) {
                drawCircle(cx, cy, 26, {200, 200, 0, 120}, false);
            }

            // Anel hover
            if (isHovered && !isCurrent) {
                drawCircle(cx, cy, 27, {255, 255, 255, 100}, false);
            }

            // Sombra
            drawCircle(cx+2, cy+2, 20, {0, 0, 0, 80}, true);

            // Círculo principal
            drawCircle(cx, cy, 20, rc, true);

            // Borda
            Color border = isCurrent ? C_PACKET : C_TEXT_DIM;
            if (isCurrent) {
                // Anel pulsante para roteador atual
                float p2 = 0.5f + 0.5f * std::sin(ticks * 0.008f);
                int pr2 = (int)(22 + 4 * p2);
                drawCircle(cx, cy, pr2, {0, 200, 255, 150}, false);
            }
            drawCircle(cx, cy, 20, border, false);
            drawCircle(cx, cy, 21, {0, 0, 0, 100}, false);

            // Ícone do tipo de roteador (iniciais)
            std::string typeStr;
            switch(r.type) {
                case RT_DR:       typeStr = "DR"; break;
                case RT_BDR:      typeStr = "BD"; break;
                case RT_ABR:      typeStr = "AB"; break;
                case RT_ASBR:     typeStr = "AS"; break;
                case RT_INTERNAL: typeStr = "IR"; break;
            }
            drawText(typeStr, cx, cy - 6, fontTiny, {255,255,255,220}, true);

            // Nome do roteador abaixo
            drawText(r.name, cx, cy + 23, fontSmall, C_TEXT_MAIN, true);

            // IP pequeno
            drawText(r.ip, cx, cy + 37, fontTiny, C_TEXT_DIM, true);

            // Distância SPF
            if (dijkstraDist[i] != INT_MAX) {
                std::string ds = "d=" + std::to_string(dijkstraDist[i]);
                Color dc2 = onPath ? C_TEXT_HIGH : C_TEXT_DIM;
                drawText(ds, cx, cy - 38, fontTiny, dc2, true);
            }

            // Visitado (nó já passado pelo pacote)
            if (r.visited && !isCurrent) {
                drawCircle(cx+12, cy-12, 5, C_TEXT_GREEN, true);
            }
        }
    }

    // ─── Renderiza o pacote animado ───────────────────────────────────
    void drawPacket() {
        int px = (int)packet.x;
        int py = (int)packet.y;
        float pulse = 0.5f + 0.5f * std::sin(ticks * 0.012f);

        // Rastro
        drawCircle(px, py, (int)(10 + 4*pulse), {0,200,255,40}, true);
        // Pacote (losango)
        setColor(C_PACKET);
        SDL_RenderDrawLine(renderer, px-10, py, px, py-10);
        SDL_RenderDrawLine(renderer, px, py-10, px+10, py);
        SDL_RenderDrawLine(renderer, px+10, py, px, py+10);
        SDL_RenderDrawLine(renderer, px, py+10, px-10, py);
        // Interior
        setColor({0, 180, 230, 200});
        SDL_RenderDrawLine(renderer, px-7, py, px, py-7);
        SDL_RenderDrawLine(renderer, px, py-7, px+7, py);
        SDL_RenderDrawLine(renderer, px+7, py, px, py+7);
        SDL_RenderDrawLine(renderer, px, py+7, px-7, py);

        drawText("PKT", px, py - 25, fontTiny, C_PACKET, true);
    }

    // ─── Renderiza mensagens flutuantes ───────────────────────────────
    void drawFloatMsgs() {
        for (auto& fm : floatMsgs) {
            if (fm.alpha <= 0) continue;
            Color c = fm.color;
            c.a = (Uint8)std::min(255.0f, fm.alpha);
            drawText(fm.text, (int)fm.x, (int)fm.y, fontSmall, c, true);
        }
    }

    // ─── Painel lateral ───────────────────────────────────────────────
    void drawPanel() {
        // Fundo do painel
        fillRect(NET_W, 0, PANEL_W, SCREEN_H, C_PANEL_BG);
        drawLine(NET_W, 0, NET_W, SCREEN_H, {60, 80, 120, 255}, 2);

        int px = NET_W + 10;
        int py = 10;

        // Título
        drawText("OSPF QUEST", px, py, fontBig, C_TEXT_HIGH);
        py += 30;
        drawLine(NET_W, py, SCREEN_W, py, {60, 80, 120, 255}, 1);
        py += 8;

        // Fase atual
        auto& ph = phases[currentPhase];
        drawText("FASE " + std::to_string(currentPhase+1) + "/" +
                 std::to_string(phases.size()), px, py, fontMed, C_TEXT_GREEN);
        py += 22;
        drawText(ph.title.substr(ph.title.find("—")+2), px, py, fontSmall, C_TEXT_MAIN);
        py += 18;

        // Objetivo (quebra em linhas de ~34 chars)
        {
            std::string obj = ph.objective;
            while (!obj.empty()) {
                size_t br = obj.find('\n');
                std::string line = (br != std::string::npos) ? obj.substr(0, br) : obj;
                // Quebra por comprimento
                while (line.size() > 36) {
                    size_t sp = line.rfind(' ', 36);
                    if (sp == std::string::npos) sp = 36;
                    drawText(line.substr(0, sp), px, py, fontTiny, C_TEXT_DIM);
                    line = line.substr(sp+1);
                    py += 14;
                }
                drawText(line, px, py, fontTiny, C_TEXT_DIM);
                py += 14;
                if (br == std::string::npos) break;
                obj = obj.substr(br+1);
            }
        }
        py += 4;
        drawLine(NET_W, py, SCREEN_W, py, {40,60,100,255}, 1);
        py += 8;

        // Status do pacote
        drawText("PACOTE", px, py, fontMed, C_TEXT_MAIN);
        py += 20;
        drawText("Pos: " + routers[currentRouter].name +
                 " (" + routerTypeName(routers[currentRouter].type) + ")",
                 px, py, fontTiny, C_TEXT_MAIN);
        py += 15;
        drawText("Destino: " + routers[destRouter].name, px, py, fontTiny, C_TEXT_MAIN);
        py += 15;

        int remCost = dijkstraDist[destRouter];
        std::string distStr = (remCost == INT_MAX) ? "∞" : std::to_string(remCost);
        drawText("Custo restante: " + distStr, px, py, fontTiny, C_TEXT_HIGH);
        py += 15;
        drawText("Saltos usados: " + std::to_string(hopsUsed) +
                 " (ótimo: " + std::to_string(optimalHops) + ")",
                 px, py, fontTiny, C_TEXT_DIM);
        py += 15;
        drawText("Score: " + std::to_string(score) + " pts",
                 px, py, fontMed, C_TEXT_HIGH);
        py += 8;

        if (phaseComplete) {
            float p = 0.5f + 0.5f * std::sin(ticks * 0.008f);
            Color cc = {(Uint8)(100+155*p), 220, 100, 255};
            drawText("✓ FASE COMPLETA!", px, py, fontMed, cc);
            py += 22;
        }
        py += 4;

        drawLine(NET_W, py, SCREEN_W, py, {40,60,100,255}, 1);
        py += 8;

        // Legenda de tipos
        drawText("LEGENDA", px, py, fontMed, C_TEXT_MAIN);
        py += 20;
        struct LegendItem { Color c; const char* label; const char* desc; };
        std::vector<LegendItem> legend = {
            {C_ROUTER_DR,  "DR",  "Designated Router"},
            {C_ROUTER_BDR, "BDR", "Backup DR"},
            {C_ROUTER_ABR, "ABR", "Area Border Router"},
            {C_ROUTER_ASB, "ASBR","AS Boundary Router"},
            {C_ROUTER_INT, "IR",  "Internal Router"},
            {C_SHORTEST,   "---", "Menor caminho (SPF)"},
            {C_DEST,       "●",   "Destino do pacote"},
        };
        for (auto& li : legend) {
            drawCircle(px+8, py+6, 7, li.c, true);
            drawText(li.desc, px+20, py, fontTiny, C_TEXT_DIM);
            py += 15;
        }
        py += 4;
        drawLine(NET_W, py, SCREEN_W, py, {40,60,100,255}, 1);
        py += 8;

        // Log OSPF
        drawText("LOG OSPF", px, py, fontMed, C_TEXT_MAIN);
        py += 20;

        int logVisible = 7;
        int logStart = std::max(0, (int)ospfLog.size() - logVisible);
        for (int i = logStart; i < (int)ospfLog.size(); i++) {
            Color lc = C_TEXT_DIM;
            const std::string& lmsg = ospfLog[i];
            if (lmsg.find("[OK]") != std::string::npos)  lc = C_TEXT_GREEN;
            if (lmsg.find("[SPF]") != std::string::npos) lc = C_TEXT_HIGH;
            if (lmsg.find("[Score]") != std::string::npos) lc = C_TEXT_HIGH;
            if (lmsg.find("===") != std::string::npos)   lc = C_TEXT_MAIN;
            // Tronca linha longa
            std::string line = lmsg;
            if (line.size() > 36) line = line.substr(0, 34) + "..";
            drawText(line, px, py, fontTiny, lc);
            py += 14;
        }

        // Botões
        for (auto& btn : buttons) {
            Color bc = btn.hovered ? C_BUTTON_HOV : C_BUTTON;
            fillRect(btn.rect.x, btn.rect.y, btn.rect.w, btn.rect.h, bc);
            drawRect(btn.rect.x, btn.rect.y, btn.rect.w, btn.rect.h, {100,140,220,255});
            drawText(btn.label,
                btn.rect.x + btn.rect.w/2,
                btn.rect.y + btn.rect.h/2 - 7,
                fontSmall, C_TEXT_MAIN, true);
        }
    }

    // ─── Overlay LSDB ────────────────────────────────────────────────
    void drawLSDB() {
        if (!showLSDB) return;
        int ox = 30, oy = 50, ow = NET_W - 60, oh = 500;
        fillRect(ox, oy, ow, oh, {10, 15, 30, 235});
        drawRect(ox, oy, ow, oh, {80, 120, 220, 255});

        int tx = ox+10, ty = oy+10;
        drawText("LSDB — Link State Database", tx, ty, fontBig, C_TEXT_HIGH);
        ty += 30;
        drawText("(banco de dados de estado de enlace — base do algoritmo SPF)", tx, ty, fontSmall, C_TEXT_DIM);
        ty += 24;

        // Tabela de LSAs
        struct LSAEntry {
            int type; std::string id; std::string adv; std::string desc; int cost;
        };
        std::vector<LSAEntry> lsaTable;
        // LSA Tipo 1: Router LSA — um por roteador
        for (auto& r : routers)
            lsaTable.push_back({1, r.ip, r.ip,
                "Router LSA: descreve links do " + r.name + " (" + routerTypeName(r.type) + ")", 0});
        // LSA Tipo 3: Summary LSA — gerado por ABRs
        lsaTable.push_back({3, "10.1.0.0/24", "10.0.0.1", "Summary LSA: rota da Área 1 (R5/ABR)", 12});
        lsaTable.push_back({3, "10.2.0.0/24", "10.0.0.4", "Summary LSA: rota da Área 2 (R4/ABR)", 8});
        // LSA Tipo 5: External LSA — gerado pelo ASBR
        lsaTable.push_back({5, "0.0.0.0/0",  "10.0.0.11", "AS-External LSA: rota default (ASBR R11)", 1});
        lsaTable.push_back({5, "192.168.0.0/16","10.0.0.11","AS-External LSA: rede BGP externa (ASBR)", 20});

        // Cabeçalho
        drawText("Tipo", tx,     ty, fontSmall, {150,200,255,255});
        drawText("Link ID",   tx+50, ty, fontSmall, {150,200,255,255});
        drawText("Adv Router",tx+170,ty, fontSmall, {150,200,255,255});
        drawText("Descrição", tx+290,ty, fontSmall, {150,200,255,255});
        ty += 18;
        drawLine(ox+5, ty, ox+ow-5, ty, {60,80,140,200}, 1);
        ty += 4;

        int shown = 0;
        for (auto& e : lsaTable) {
            if (ty > oy + oh - 30) break;
            Color tc = (e.type==1)?C_ROUTER_INT:(e.type==3)?C_ROUTER_ABR:C_ROUTER_ASB;
            drawText("T" + std::to_string(e.type), tx, ty, fontTiny, tc);
            drawText(e.id,    tx+50, ty, fontTiny, C_TEXT_MAIN);
            drawText(e.adv,   tx+170,ty, fontTiny, C_TEXT_DIM);
            // Tronca descrição
            std::string d = e.desc;
            if (d.size() > 42) d = d.substr(0,40) + "..";
            drawText(d, tx+290, ty, fontTiny, C_TEXT_DIM);
            ty += 15;
            shown++;
        }

        ty += 10;
        drawText("T1=Router LSA  T3=Summary LSA (ABR)  T5=AS-External LSA (ASBR)", 
            tx, ty, fontTiny, {120,160,220,200});
        ty += 16;
        drawText("[Clique em LSDB para fechar]", tx, ty, fontTiny, C_TEXT_DIM);
    }

    // ─── Overlay SPF Steps ───────────────────────────────────────────
    void drawSPFSteps() {
        if (!showSPFSteps) return;
        int ox = 30, oy = 50, ow = NET_W - 60, oh = 460;
        fillRect(ox, oy, ow, oh, {10, 15, 30, 235});
        drawRect(ox, oy, ow, oh, {255, 200, 0, 200});

        int tx = ox+10, ty = oy+10;
        drawText("SPF — Algoritmo de Dijkstra (passo a passo)", tx, ty, fontBig, C_TEXT_HIGH);
        ty += 28;
        drawText("Calculando menor caminho de " + routers[currentRouter].name + 
                 " até " + routers[destRouter].name + ":", tx, ty, fontSmall, C_TEXT_MAIN);
        ty += 22;

        drawText("Passo", tx,     ty, fontSmall, {150,200,255,255});
        drawText("Nó",    tx+70,  ty, fontSmall, {150,200,255,255});
        drawText("Custo", tx+140, ty, fontSmall, {150,200,255,255});
        drawText("Via (predecessor)", tx+200, ty, fontSmall, {150,200,255,255});
        drawText("Área", tx+370,  ty, fontSmall, {150,200,255,255});
        ty += 18;
        drawLine(ox+5, ty, ox+ow-5, ty, {80,100,160,200}, 1);
        ty += 4;

        // Mostra caminho SPF como passos de Dijkstra
        // Reconstrói manualmente para visualização passo a passo
        struct DStep { int node; int cost; int prev; };
        std::vector<DStep> steps;
        {
            int n = (int)routers.size();
            std::vector<int> dist(n, INT_MAX), prev2(n,-1);
            std::vector<bool> visited(n,false);
            dist[currentRouter] = 0;
            std::priority_queue<std::pair<int,int>,
                std::vector<std::pair<int,int>>,
                std::greater<>> pq;
            pq.push({0, currentRouter});
            while (!pq.empty()) {
                auto [d, u] = pq.top(); pq.pop();
                if (visited[u]) continue;
                visited[u] = true;
                steps.push_back({u, d, prev2[u]});
                for (auto& lk : links) {
                    int v = -1;
                    if (lk.from == u && lk.isActive) v = lk.to;
                    else if (lk.to == u && lk.isActive) v = lk.from;
                    if (v<0 || visited[v]) continue;
                    int nd = d + lk.cost;
                    if (nd < dist[v]) { dist[v]=nd; prev2[v]=u; pq.push({nd,v}); }
                }
            }
        }

        int step = 1;
        for (auto& s : steps) {
            if (ty > oy + oh - 40) { drawText("...", tx, ty, fontTiny, C_TEXT_DIM); break; }
            bool isOnPath = false;
            for (int p : shortestPath) if (p == s.node) { isOnPath = true; break; }
            Color rc = isOnPath ? C_TEXT_HIGH : C_TEXT_DIM;
            drawText(std::to_string(step), tx, ty, fontTiny, rc);
            drawText(routers[s.node].name, tx+70, ty, fontTiny, routerColor(routers[s.node].type));
            std::string cs = (s.cost==INT_MAX)?"∞":std::to_string(s.cost);
            drawText(cs, tx+140, ty, fontTiny, rc);
            std::string via = (s.prev==-1)?"(origem)":routers[s.prev].name;
            drawText(via, tx+200, ty, fontTiny, C_TEXT_DIM);
            drawText("Area " + std::to_string(routers[s.node].area), tx+370, ty, fontTiny, C_TEXT_DIM);
            ty += 15;
            step++;
        }

        ty += 8;
        // Caminho ótimo
        drawText("Caminho ótimo: ", tx, ty, fontSmall, C_TEXT_GREEN);
        std::string pathStr;
        for (int i = 0; i < (int)shortestPath.size(); i++) {
            pathStr += routers[shortestPath[i]].name;
            if (i+1<(int)shortestPath.size()) pathStr += " → ";
        }
        drawText(pathStr, tx+130, ty, fontSmall, C_TEXT_HIGH);
        ty += 20;
        if (dijkstraDist[destRouter] != INT_MAX)
            drawText("Custo total: " + std::to_string(dijkstraDist[destRouter]),
                tx, ty, fontSmall, C_TEXT_HIGH);
        ty += 18;
        drawText("[Clique em SPF Steps para fechar]", tx, ty, fontTiny, C_TEXT_DIM);
    }

    // ─── Tooltip ─────────────────────────────────────────────────────
    void drawTooltip() {
        if (!tooltip.active) return;
        int tw = 290;
        int th = 20 + (int)tooltip.lines.size() * 15 + 10;
        int tx = (int)tooltip.x;
        int ty = (int)tooltip.y;
        // Ajuste para não sair da tela
        if (tx + tw > NET_W - 5) tx = NET_W - tw - 5;
        if (ty + th > SCREEN_H - 5) ty = SCREEN_H - th - 5;
        if (tx < 5) tx = 5;
        if (ty < 5) ty = 5;

        fillRect(tx, ty, tw, th, C_TOOLTIP_BG);
        drawRect(tx, ty, tw, th, {100, 140, 220, 255});
        drawText(tooltip.title, tx+8, ty+6, fontMed, C_TEXT_HIGH);
        int ly = ty + 24;
        for (auto& line : tooltip.lines) {
            drawText(line, tx+8, ly, fontTiny, C_TEXT_MAIN);
            ly += 15;
        }
    }

    // ─── Instrução inicial ───────────────────────────────────────────
    void drawHUD() {
        // Instrução no topo da área de rede
        int iy = SCREEN_H - 28;
        fillRect(0, iy, NET_W, 28, {10, 15, 30, 210});
        drawText("Clique em roteador adjacente para mover | Clique no roteador atual para ver detalhes | "
                 "Use LSDB e SPF Steps para explorar",
                 10, iy + 7, fontTiny, C_TEXT_DIM);

        // Conceitos da fase no topo
        auto& ph = phases[currentPhase];
        fillRect(0, 0, NET_W, 26, {10, 15, 30, 200});
        std::string conceptStr = "Conceitos: ";
        for (int i = 0; i < (int)ph.concepts.size(); i++) {
            conceptStr += ph.concepts[i];
            if (i+1 < (int)ph.concepts.size()) conceptStr += "  •  ";
        }
        drawText(conceptStr, 10, 5, fontTiny, C_TEXT_GREEN);
    }

    // ─── Render principal ─────────────────────────────────────────────
    void render() {
        setColor(C_BG);
        SDL_RenderClear(renderer);

        drawAreas();
        drawLinks();
        drawRouters();
        drawPacket();
        drawFloatMsgs();
        drawPanel();
        drawLSDB();
        drawSPFSteps();
        drawTooltip();
        drawHUD();

        SDL_RenderPresent(renderer);
    }

    // ─── Loop principal ───────────────────────────────────────────────
    void run() {
        SDL_Event ev;
        while (running) {
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) running = false;
                if (ev.type == SDL_KEYDOWN) {
                    if (ev.key.keysym.sym == SDLK_ESCAPE) running = false;
                    if (ev.key.keysym.sym == SDLK_l) { showLSDB = !showLSDB; showSPFSteps = false; }
                    if (ev.key.keysym.sym == SDLK_s) { showSPFSteps = !showSPFSteps; showLSDB = false; }
                    if (ev.key.keysym.sym == SDLK_r) setupPhase(currentPhase);
                    if (ev.key.keysym.sym == SDLK_n) {
                        if (currentPhase+1 < (int)phases.size())
                            setupPhase(currentPhase+1);
                    }
                    if (ev.key.keysym.sym == SDLK_t) tooltip.active = false;
                }
                if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                    // Fecha overlays primeiro
                    if (showLSDB || showSPFSteps) {
                        showLSDB = false; showSPFSteps = false;
                    } else {
                        handleClick(ev.button.x, ev.button.y);
                    }
                }
                if (ev.type == SDL_MOUSEMOTION) {
                    // Fecha tooltip se mouse longe do roteador
                    if (tooltip.active) {
                        bool near = false;
                        for (auto& r : routers) {
                            float dx = ev.motion.x - r.x;
                            float dy = ev.motion.y - r.y;
                            if (dx*dx+dy*dy < 35*35) { near=true; break; }
                        }
                        if (!near) tooltip.active = false;
                    }
                }
            }
            update();
            render();
            SDL_Delay(16); // ~60fps
        }
    }

    // ─── Destruição ───────────────────────────────────────────────────
    void cleanup() {
        if (fontBig)   TTF_CloseFont(fontBig);
        if (fontMed)   TTF_CloseFont(fontMed);
        if (fontSmall) TTF_CloseFont(fontSmall);
        if (fontTiny)  TTF_CloseFont(fontTiny);
        if (renderer)  SDL_DestroyRenderer(renderer);
        if (window)    SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
    }
};

// ─── main ─────────────────────────────────────────────────────────────
int main(int argc, char* argv[]) {
    OSPFGame game;
    if (!game.init()) {
        std::cerr << "Falha ao inicializar o jogo.\n";
        return 1;
    }
    game.run();
    game.cleanup();
    return 0;
}
