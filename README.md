# 🎮 ARC GHOST — Console Edition

> Pac-Man reimaginado em C puro, com arquitetura MVC e estruturas de dados acadêmicas integradas ao gameplay.

Projeto desenvolvido para a disciplina de **Estruturas de Dados** — Análise e Desenvolvimento de Sistemas, 3.º Período — **UniCesumar**.

---

## Sobre o Projeto

**ARC GHOST** é uma versão customizada do clássico Pac-Man, construída inteiramente em C11 com renderização ANSI no terminal. Cada mecânica do jogo é sustentada por uma estrutura de dados real:

| Estrutura | Onde é usada |
|---|---|
| Árvore Binária de Busca (BST) | Ranking de high scores com inserção, busca e remoção |
| Árvore AVL (balanceada) | Inventário de power-ups com balanceamento automático |
| Grafo (matriz + lista de adjacência) | Representação do labirinto e cálculo de rotas |
| BFS | IA do fantasma Pinky + modo Auto-Play |
| DFS | IA do fantasma Inky |
| Dijkstra | IA do fantasma Blinky (caminho mínimo) |
| 7 Algoritmos de Ordenação | Benchmark de sorts na tela de ranking |

---

## Funcionalidades

### Jogabilidade
- Labirinto clássico 28×31 com túneis laterais
- Pac-Man controlável com **WASD** ou **setas direcionais**
- 4 fantasmas com IAs distintas (Dijkstra, BFS, DFS, Manhattan)
- Power pellets que tornam os fantasmas vulneráveis
- Sistema de combo ao comer fantasmas (200 → 400 → 800 → 1600 pts)
- 3 vidas iniciais com animação de morte
- Progressão de níveis: ao vencer, avança automaticamente para o próximo mapa
- Reset completo entre fases mantendo pontuação e vidas

### Mapas
O jogo conta com **9 opções de mapa**:

| # | Nome | Descrição |
|---|---|---|
| 0 | Clássico | Equilibrado, fiel ao layout original |
| 1 | Arena aberta | Mais espaço aberto para correr e reagir |
| 2 | Túneis múltiplos | Múltiplos túneis e atalhos surpresa |
| 3 | Labirinto duro | Mais paredes, curvas e risco |
| 4 | A Fortaleza | Centro blindado, voltas longas para fugir |
| 5 | A Ampulheta | Afunila no meio, cuidado com emboscadas |
| 6 | Grade Manhattan | Muitos cruzamentos, teste duro para a IA |
| 7 | Rota de Fuga | Corredores sem saída, risco e recompensa |
| 8 | Aleatório | Layout surpresa a cada partida |

### Modo Auto-Play
Algoritmo de **Simulated Annealing** com horizonte de 14 passos e 220 iterações por frame. Quando um power pellet está ativo, entra em modo **HUNT** priorizando fantasmas vulneráveis.

### Interface
- Renderização com **ANSI escape codes** (256 cores)
- Auto-tiling das paredes com caracteres Unicode box-drawing
- Redimensionamento automático do terminal ao iniciar
- Alerta visual caso o terminal seja menor que 154×38
- Painel lateral em tempo real com dados das estruturas (BST, AVL, Grafo, Dots)
- Overlay de bônus ao comer fantasmas
- Telas dedicadas: Menu, Splash, Pausa, Game Over, Vitória, Ranking, Ajuda, Saída

### Ranking
- Top 10 com pódio para os 3 primeiros
- Nome do jogador solicitado ao iniciar a partida
- Benchmark dos 7 algoritmos de ordenação com tempo em µs
- Scores armazenados em BST durante a sessão

---

## Arquitetura MVC

```
arc-ghost/
├── pacman.h          ← Cabeçalho unificado (structs, enums, protótipos)
├── Makefile
├── controller/
│   └── controller.c  ← Loop principal, input, auto-play SA
├── model/
│   └── model.c       ← BST, AVL, Grafo, algoritmos, física do jogo
└── view/
    └── view.c        ← Renderização ANSI, telas, HUD, painel lateral
```

O `model.c` nunca acessa a tela. O `view.c` nunca modifica dados. O `controller.c` conecta os dois.

---

## Como Compilar e Executar

### Requisitos
- GCC (C11 ou superior)
- Terminal com suporte a cores ANSI 256 (recomendado: Windows Terminal + WSL, GNOME Terminal, iTerm2)
- Tamanho mínimo de terminal: **154 colunas × 38 linhas**

### Linux / macOS / WSL
```bash
make
./pacman_game
```

### Limpeza
```bash
make clean
```

---

## Controles

| Tecla | Ação |
|---|---|
| `W A S D` ou `↑ ← ↓ →` | Mover Pac-Man |
| `P` | Pausar / Despausar |
| `Q` | Voltar ao menu principal |
| `H` | Tela de ajuda |
| `A` | Iniciar Auto-Play (no menu) |
| `M` / `A` / `D` ou `◀ ▶` | Trocar mapa no menu |
| `ENTER` | Confirmar seleção |

---

## Estruturas de Dados em Detalhes

### BST — High Scores
Operações implementadas: `insert`, `search`, `remove` (3 casos), `inorder`, `inorder_rev`, `height`, `count`, `min`, `max`, `free`.

### AVL — Power-ups
As 4 rotações implementadas: simples direita (LL), simples esquerda (RR), dupla esquerda-direita (LR), dupla direita-esquerda (RL). Fator de balanceamento exibido em tempo real no painel.

### Grafo — Labirinto
Dupla representação simultânea: **matriz de adjacência** (`V²` inteiros) e **lista de adjacência** (AdjNode encadeada). Construído automaticamente a partir do grid ao carregar cada mapa.

### Algoritmos de Busca
- **Dijkstra** → Blinky persegue pelo caminho de menor custo
- **BFS** → Pinky antecipa a posição do Pac-Man
- **DFS** → Inky com comportamento caótico e imprevisível
- **Manhattan** → Clyde com distância direta e simples

### Ordenação (Benchmark)
Todos os 7 algoritmos são executados sobre o histórico de scores ao vencer uma fase, com medição de tempo via `clock()`:

`Bubble` · `Selection` · `Insertion` · `Shell` · `Merge` · `Quick` · `Heap`

---

## Checklist de Requisitos Atendidos

- [x] BST com inserção, busca, remoção e cálculos (altura, contagem, min, max)
- [x] AVL com 4 rotações automáticas e fator de balanceamento no painel
- [x] Grafo em dupla representação (matriz + lista)
- [x] DFS, BFS e Dijkstra controlando fantasmas distintos
- [x] 7 sorts com benchmark de tempo na tela de ranking
- [x] Nome do jogador solicitado antes de gravar na BST
- [x] Tela de ajuda com explicação das estruturas
- [x] Auto-Play com Simulated Annealing e modo HUNT
- [x] Redimensionamento automático do terminal
- [x] Progressão de fases com reset completo de estado
- [x] 9 mapas incluindo modo aleatório

---

## Créditos

Desenvolvido por **Leonardo Henrique**
Disciplina: Estruturas de Dados — ADS 3.º Período
Instituição: UniCesumar · 2026
