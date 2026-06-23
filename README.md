# 🌐 OSPF Quest — Simulador Interativo de Roteamento OSPF

> **Trabalho de Seminário — Redes de Computadores**  
> Tema: *Intra-AS Routing — OSPF (Open Shortest Path First)*  
> Desenvolvido em C++ com SDL2

---

## 📖 Sobre o Projeto

**OSPF Quest** é um jogo educacional com interface gráfica (GUI) desenvolvido para tornar os conceitos do protocolo OSPF tangíveis e interativos. Em vez de apenas ler sobre roteamento, o jogador *é* o pacote — navegando por uma rede OSPF real, tomando decisões de roteamento, visualizando o algoritmo Dijkstra em tempo real e explorando os elementos que compõem um Sistema Autônomo.

Cada elemento visual do jogo mapeia diretamente para um conceito do protocolo:

| Elemento do Jogo | Conceito OSPF |
|---|---|
| Losango azul animado (PKT) | Pacote de dados sendo roteado |
| Círculos coloridos (R1–R11) | Roteadores OSPF com tipos distintos |
| Números nas arestas | Custo do enlace (métrica OSPF) |
| Caminho amarelo destacado | Resultado do algoritmo SPF/Dijkstra |
| Regiões coloridas no fundo | Áreas OSPF (Backbone, Stub) |
| Log lateral | Mensagens do protocolo (Hello, DBD, LSR, LSU, LSAck) |

---

## 🗺️ Topologia da Rede

A rede simulada representa um **Sistema Autônomo (AS)** completo com **11 roteadores** organizados em **3 áreas OSPF**:

```
                    ╔══════════════════════════════════════════╗
                    ║         ÁREA 0 — BACKBONE                ║
   ╔══════════╗     ║   ┌────┐   1    ┌────┐              ┌─────┐
   ║  ÁREA 1  ║     ║   │ R1 │───────►│ R2 │──────────────│ R11 │
   ║  STUB    ║     ║   │ DR │   ◄────│BDR │   1          │ASBR │
   ║          ║     ║   └──┬─┘        └──┬─┘              └──┬──┘
   ║  ┌───┐   ║     ║      │4             │5  1              │
   ║  │R6 │   ║     ║      ▼             ▼                  │
   ║  │ IR│   ║     ║   ┌────┐   3    ┌────┐   2        ┌───┤
   ║  └─┬─┘   ║     ║   │ R3 │───────►│ R4 │────────────│R10│
   ║   3│     ║     ║   │ IR │        │ABR │            │ IR│
   ║  ┌─▼─┐   ║     ╚═══╪════╪════════╪════╪════════════╪═══╪══╝
   ║  │R7 │   ║         │    │        │    │            │   │
   ║  │ IR│◄──╬─ R5/ABR─┘    │        │    │  ╔══════════╪═══╪══╗
   ║  └───┘   ║              │        │    │  ║  ÁREA 2  │   │  ║
   ╚══════════╝              └────────┤    │  ║  STUB    │   │  ║
                                      │    │  ║        ┌─┴─┐ │  ║
                                      └────┼──╬───────►│R8 │ │  ║
                                           │  ║        │ IR│ │  ║
                                           └──╬───────►│R9 │─┘  ║
                                              ║        │ IR│     ║
                                              ║        └───┘     ║
                                              ╚══════════════════╝
```

### Roteadores e seus papéis

| Roteador | Tipo | Área | IP | Priority | Papel no OSPF |
|---|---|---|---|---|---|
| **R1** | DR | 0 | 10.0.0.1 | 128 | Designated Router — centraliza LSAs na rede broadcast do backbone |
| **R2** | BDR | 0 | 10.0.0.2 | 64 | Backup DR — monitora o DR e assume em caso de falha |
| **R3** | Internal | 0 | 10.0.0.3 | 1 | Roteador interno do backbone; não elegível a DR |
| **R4** | ABR | 0/2 | 10.0.0.4 | 32 | Interliga backbone com Área 2; gera Summary LSAs |
| **R5** | ABR | 0/1 | 10.1.0.1 | 32 | Interliga backbone com Área 1; injeta rota padrão na stub |
| **R6** | Internal | 1 | 10.1.0.2 | 1 | Roteador interno da Área 1 (Stub) |
| **R7** | Internal | 1 | 10.1.0.3 | 1 | Roteador interno da Área 1 — ponto de início do jogo |
| **R8** | Internal | 2 | 10.2.0.1 | 1 | Roteador interno da Área 2 |
| **R9** | Internal | 2 | 10.2.0.2 | 1 | Roteador interno da Área 2 |
| **R10** | Internal | 2 | 10.2.0.3 | 1 | Roteador interno da Área 2 |
| **R11** | ASBR | 0 | 10.0.0.11 | 8 | AS Boundary Router — conecta o AS a redes externas (BGP) |

---

## 🧠 Conceitos OSPF Abordados

### 1. Sistema Autônomo (AS) e Áreas

O OSPF é um protocolo de **roteamento intra-AS** (dentro de um único Sistema Autônomo). Para escalar em redes grandes, o OSPF divide o AS em **áreas**:

- **Área 0 (Backbone):** obrigatória; todas as outras áreas devem se conectar a ela. No jogo, aparece como o grande retângulo azul central.
- **Área Stub:** não recebe LSAs externos (Tipo 5). O ABR injeta uma rota padrão (`0.0.0.0/0`) como substituto. Reduz o tamanho da LSDB. No jogo, Área 1 e Área 2 são stubs.
- **Divisão hierárquica:** limita o escopo da inundação de LSAs, reduzindo o uso de CPU e memória.

### 2. Tipos de Roteadores OSPF

```
┌─────────────────────────────────────────────────────────────┐
│                    SISTEMA AUTÔNOMO                          │
│   ┌─── Área 1 ──┐    ┌──── Área 0 ────┐    ┌── Área 2 ──┐  │
│   │             │    │                 │    │            │  │
│   │  [IR]  [IR] │◄──►│[ABR]  [DR] [IR]│◄──►│[IR]  [IR]  │  │
│   │             │    │      [BDR]      │    │            │  │
│   └─────────────┘    │  [ABR]  [ASBR]─┼────┼──► Internet│  │
│                       └─────────────────┘    └────────────┘  │
└─────────────────────────────────────────────────────────────┘
```

| Tipo | Cor no Jogo | Característica |
|---|---|---|
| **IR** (Internal Router) | 🔵 Azul | Todas as interfaces na mesma área; uma única LSDB |
| **ABR** (Area Border Router) | 🟠 Laranja | Interfaces em 2+ áreas; mantém LSDBs separadas; gera Summary LSAs |
| **ASBR** (AS Boundary Router) | 🔴 Vermelho | Conecta o AS a redes externas; gera AS-External LSAs |
| **DR** (Designated Router) | 🟢 Verde | Eleito em redes multi-acesso; centraliza flood de LSAs |
| **BDR** (Backup DR) | 🟡 Verde-claro | Backup do DR; eleito simultaneamente |

### 3. Eleição de DR e BDR

Em redes **multi-acesso** (broadcast, como Ethernet), todos os roteadores formariam adjacência entre si — O(n²) adjacências. Para evitar isso, o OSPF elege um **DR** e um **BDR**:

```
Critério de eleição:
  1º) Maior Router Priority (0–255; 0 = não elegível)
  2º) Maior Router ID (em caso de empate)

No jogo:
  R1 (priority=128) → eleito DR   ✓
  R2 (priority=64)  → eleito BDR  ✓
  R3 (priority=1)   → DROTHER (forma adjacência FULL só com DR e BDR)
```

**Consequência:** em vez de n×(n-1)/2 adjacências, temos apenas 2×(n-2) adjacências. Com 5 roteadores: 10 → 6.

### 4. Processo de Adjacência OSPF

Antes de trocar informações de roteamento, dois roteadores OSPF precisam estabelecer **adjacência**. O processo segue uma máquina de estados:

```
DOWN → INIT → 2-WAY → EXSTART → EXCHANGE → LOADING → FULL
  │      │       │        │          │          │        │
  │    Hello   Hello    DBD        DBD        LSR      ✓ OK
  │    recvd   bidirecional  negociação  troca     LSU/LSAck
  │
  └─ Sem contato com vizinho
```

O log lateral do jogo mostra estas mensagens em tempo real quando o pacote se move entre roteadores.

### 5. Tipos de LSA (Link State Advertisement)

Os LSAs são os "anúncios" que os roteadores trocam para construir a LSDB. Clique no botão **LSDB** para ver a tabela completa:

| Tipo | Nome | Gerado por | Escopo | No Jogo |
|---|---|---|---|---|
| **1** | Router LSA | Todo roteador | Intra-área | Cada R1–R11 gera o seu |
| **2** | Network LSA | DR | Intra-área | R1 (DR) gera para a rede broadcast |
| **3** | Summary LSA | ABR | Inter-área | R4 e R5 anunciam rotas entre áreas |
| **4** | ASBR Summary | ABR | Inter-área | Localiza o ASBR (R11) para outras áreas |
| **5** | AS-External LSA | ASBR | Todo o AS | R11 anuncia rotas externas (BGP/Internet) |

> **Stub Area:** não aceita LSAs do Tipo 5. O ABR injeta uma rota padrão (Tipo 3 com prefixo 0.0.0.0/0) no lugar.

### 6. Algoritmo SPF — Dijkstra

O OSPF usa o algoritmo de **Dijkstra** para calcular o menor caminho a partir da LSDB completa. O botão **SPF Steps** mostra cada iteração:

```
Entrada: LSDB (grafo com custos nos enlaces)
Saída:   Árvore de caminhos mínimos com raiz no roteador local

Passo a passo (exemplo, saindo de R7):
  Iteração 1: Visita R7  (custo 0)
  Iteração 2: Visita R6  (custo 3, via R7)
  Iteração 3: Visita R5  (custo 11, via R6) ou (custo 10 via R7) → escolhe menor
  Iteração 4: Visita R1  (custo 12, via R5)
  ...e assim por diante
```

O caminho ótimo fica **destacado em amarelo** no grafo após cada movimento.

### 7. Custo de Enlace (Métrica OSPF)

A métrica do OSPF é baseada em **largura de banda**:

```
Custo = Bandwidth de Referência / Bandwidth do Enlace
Custo = 100 Mbps / Bandwidth (Mbps)   [padrão Cisco]
Custo mínimo = 1
```

Exemplos visíveis nos links do jogo:

| Enlace | Bandwidth | Custo |
|---|---|---|
| R1 ↔ R2 | 1 Gbps | 1 |
| R1 ↔ R4 | 50 Mbps | 2 |
| R1 ↔ R3 | 25 Mbps | 4 |
| R5 ↔ R6 | 12 Mbps | 8 |
| R5 ↔ R7 | 10 Mbps | 10 |

> **Impacto no jogo:** o caminho com menos saltos não é necessariamente o melhor. Um caminho com 4 saltos por links Gigabit pode ser mais barato que 2 saltos por links lentos.

### 8. Mensagens do Protocolo OSPF

O log lateral simula as 5 mensagens OSPF trocadas durante a operação da rede:

| Mensagem | Tipo | Função |
|---|---|---|
| **Hello** | Tipo 1 | Descoberta e manutenção de vizinhos; contém Router ID, área, timers |
| **DBD** (Database Description) | Tipo 2 | Resumo das LSAs que o roteador possui — troca inicial |
| **LSR** (Link State Request) | Tipo 3 | Solicita LSAs específicos que faltam na LSDB local |
| **LSU** (Link State Update) | Tipo 4 | Envia as LSAs solicitadas (ou atualizações) |
| **LSAck** (Acknowledgement) | Tipo 5 | Confirma recebimento de LSAs — garante confiabilidade |

---

## 🎮 Como Jogar

### Objetivo

Você controla um **pacote de dados** (losango azul) navegando pela rede OSPF. Em cada fase, você deve levar o pacote do roteador de origem ao destino usando o caminho mais eficiente.

### Controles

| Ação | Como fazer |
|---|---|
| **Mover o pacote** | Clique em qualquer roteador adjacente ao atual |
| **Ver detalhes do roteador** | Clique no roteador onde o pacote está |
| **Abrir LSDB** | Botão `LSDB` ou tecla `L` |
| **Ver passos do SPF** | Botão `SPF Steps` ou tecla `S` |
| **Reiniciar fase** | Botão `Reiniciar` ou tecla `R` |
| **Próxima fase** | Botão `Próxima Fase` ou tecla `N` |
| **Fechar overlays** | Clique em qualquer lugar da área da rede |
| **Sair** | Tecla `ESC` |

### Sistema de Pontuação

| Evento | Pontos |
|---|---|
| Mover pelo caminho ótimo (SPF) | +100 pts |
| Mover fora do caminho ótimo | +20 pts |
| Entregar o pacote no destino | +500 pts |
| Bônus por eficiência (saltos extras = menos bônus) | +0 a +200 pts |

### Feedback Visual

```
 ●  Roteador atual — anel pulsante ciano
 ●  Roteador destino — anel pulsante rosa
 ─── Caminho SPF ótimo — linha amarela espessa
 ─── Enlace já visitado — linha verde
 d=X  Distância SPF calculada (aparece acima de cada nó)
 ✓   Nó já visitado pelo pacote (bolinha verde no canto)
 B   Indica rede do tipo broadcast (multi-acesso)
```

---

## 📚 As 4 Fases do Jogo

### Fase 1 — Hello & Vizinhança
- **Rota:** R7 → R6
- **Conceitos:** Hello Packets, processo de adjacência, Stub Area, DR/BDR
- **Dica:** Observe o log OSPF — as mensagens Hello, DBD, LSR, LSU e LSAck aparecem a cada movimento. Clique em R7 para ler sobre o processo de vizinhança.

### Fase 2 — SPF / Dijkstra
- **Rota:** R5 → R4
- **Conceitos:** Algoritmo Dijkstra, custo de enlace, LSDB, inundação de LSA
- **Dica:** Use o overlay **SPF Steps** para ver o Dijkstra iteração por iteração. Note que o caminho via R1 (custo 4) é melhor que ir direto por links mais lentos.

### Fase 3 — Inter-área e ASBR
- **Rota:** R8 → R11
- **Conceitos:** Summary LSA (Tipo 3), AS-External LSA (Tipo 5), tipos de roteador, fronteira de AS
- **Dica:** Abra a **LSDB** para ver os LSAs Tipo 3 que o ABR (R4) gera para anunciar a Área 2 para o backbone, e os LSAs Tipo 5 que o ASBR R11 propaga.

### Fase 4 — Caminho Ótimo Completo
- **Rota:** R7 → R11
- **Conceitos:** Todos os anteriores integrados
- **Dica:** O caminho ótimo atravessa 3 áreas. Use tudo que aprendeu: olhe as distâncias SPF (`d=X`) acima de cada nó e siga o trajeto amarelo.

---

## 🔧 Compilação e Execução

### Dependências

- **Compilador:** g++ com suporte a C++17
- **SDL2:** biblioteca de janela e renderização 2D
- **SDL2_ttf:** renderização de texto com fontes TrueType

### Ubuntu / Debian

```bash
# Instalar dependências
sudo apt update
sudo apt install g++ libsdl2-dev libsdl2-ttf-dev

# Compilar
g++ ospf_game.cpp -o ospf_game $(pkg-config --cflags --libs sdl2 SDL2_ttf) -std=c++17 -O2

# Executar
./ospf_game
```

### Arch Linux / Manjaro

```bash
sudo pacman -S gcc sdl2 sdl2_ttf
g++ ospf_game.cpp -o ospf_game $(pkg-config --cflags --libs sdl2 SDL2_ttf) -std=c++17 -O2
./ospf_game
```

### Fedora / RHEL

```bash
sudo dnf install gcc-c++ SDL2-devel SDL2_ttf-devel
g++ ospf_game.cpp -o ospf_game $(pkg-config --cflags --libs sdl2 SDL2_ttf) -std=c++17 -O2
./ospf_game
```

### macOS (Homebrew)

```bash
brew install sdl2 sdl2_ttf
g++ ospf_game.cpp -o ospf_game $(pkg-config --cflags --libs sdl2 SDL2_ttf) -std=c++17 -O2
./ospf_game
```

---

## 🏗️ Arquitetura do Código

O projeto é um único arquivo `.cpp` de ~1.400 linhas organizado em seções bem definidas:

```
ospf_game.cpp
│
├── Estruturas de dados
│   ├── Router      — nó da rede (tipo, área, IP, priority, descrição)
│   ├── Link        — aresta (custo, bandwidth, tipo p2p/broadcast)
│   ├── GamePhase   — configuração de cada fase (origem, destino, conceitos)
│   ├── Tooltip     — caixa de detalhes ao clicar no roteador atual
│   ├── FloatMsg    — mensagens flutuantes animadas ("+100 pts", "LSA propagado")
│   └── PacketAnim  — estado e posição do pacote animado
│
├── OSPFGame (classe principal)
│   ├── buildNetwork()   — define os 11 roteadores e 16 links
│   ├── buildPhases()    — define as 4 fases do jogo
│   ├── runDijkstra()    — implementação do algoritmo SPF/Dijkstra
│   ├── buildShortestPath() — reconstrói o caminho a partir dos predecessores
│   ├── handleClick()    — lógica de interação (mover pacote, abrir tooltip)
│   ├── update()         — animação do pacote, mensagens flutuantes, hover
│   ├── render()         — orquestra toda a renderização
│   │   ├── drawAreas()      — regiões coloridas das áreas OSPF
│   │   ├── drawLinks()      — arestas com custo e destaque SPF
│   │   ├── drawRouters()    — nós com tipo, nome, IP, distância SPF
│   │   ├── drawPacket()     — losango animado com trail
│   │   ├── drawPanel()      — painel lateral (status, legenda, log, botões)
│   │   ├── drawLSDB()       — overlay da tabela de LSAs
│   │   ├── drawSPFSteps()   — overlay dos passos do Dijkstra
│   │   └── drawTooltip()    — tooltip com detalhes do roteador
│   └── run()            — loop principal (eventos → update → render)
│
└── main()
```

### Decisões de Design

- **Sem bibliotecas externas além de SDL2:** facilita compilação em qualquer sistema Linux/macOS.
- **Grafo em listas de adjacência implícita:** os links são buscados por varredura linear (rede pequena, O(n) aceitável).
- **Dijkstra com priority_queue:** implementação clássica com min-heap, idêntica à usada em roteadores reais.
- **Renderização software-friendly:** sem shaders, sem OpenGL — puro SDL2 com blending de alpha.
- **Estado do jogo em memória:** tudo na classe `OSPFGame`, sem arquivos externos ou banco de dados.

---

## 📐 Referência Rápida OSPF

```
RFC 2328 — OSPF Version 2

Métricas:
  Custo = 100 Mbps / Bandwidth
  Custo mínimo = 1 (links ≥ 100 Mbps)

Timers padrão:
  Hello Interval:    10s (broadcast), 30s (p2p)
  Dead Interval:     4 × Hello Interval
  Retransmit:        5s

Tipos de área:
  Backbone (0)    — obrigatória, propaga tudo
  Stub            — sem LSA Tipo 5 externo
  NSSA            — stub com LSA Tipo 7 (externo limitado)
  Totally Stub    — sem Tipo 3, 4, 5 (só rota padrão)

Tipos de LSA:
  1 — Router LSA       (intra-área)
  2 — Network LSA      (intra-área, gerado pelo DR)
  3 — Summary LSA      (inter-área, gerado pelo ABR)
  4 — ASBR Summary     (inter-área, gerado pelo ABR)
  5 — AS-External LSA  (todo o AS, gerado pelo ASBR)
  7 — NSSA External    (somente em NSSA)
```

---

## 👤 Autor

Desenvolvido como projeto de seminário para a disciplina de **Redes de Computadores**.  
Tema: *Roteamento Intra-AS — OSPF (Open Shortest Path First)* — RFC 2328.

---

*"O OSPF não é apenas um protocolo de roteamento — é um mapa colaborativo, desenhado por cada roteador da rede em conjunto."*
