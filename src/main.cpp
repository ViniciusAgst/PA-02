/*
 * Automacao - Arduino Mega 2560
 *
 * Logica:
 *  - Entradas ativas em LOW (botoes/sensores).
 *  - Emergencia NC: LOW = circuito normal; HIGH = emergencia/rompimento.
 *  - Rele ativo em LOW: comando logico true = rele energizado.
 *  - LCD 20x4 paralelo, biblioteca LiquidCrystal.
 *
 * ATENCAO:
 *  - Preencha pinout.h antes de ligar a maquina.
 *  - A emergencia deve possuir circuito de seguranca independente do Arduino.
 *  - Teste inicialmente sem carga mecanica e com energia/pressao controladas.
 */

#include <Arduino.h>
#include <LiquidCrystal.h>
#include "pinout.h"

// ---------------- CONFIGURACOES ----------------
static const uint32_t DEBOUNCE_MS       = 35;
static const uint32_t TEMPO_MOVIMENTO_MS = 5000;
static const uint32_t TEMPO_ESPERA_MS   = 1000;
static const uint32_t LCD_INTERVAL_MS   = 250;
static const uint32_t SERIAL_INTERVAL_MS = 500;

static const uint8_t N_MAG = 10;
static const uint8_t N_OPT = 4;
static const uint8_t N_PISTOES = 5;
static const uint8_t N_VIBRADORES = 4;

// Ordem logica dos pistoes:
// 0 terminal, 1 porca, 2 parafuso, 3 parafusadeira, 4 extrator.
// TRUE nas saidas significa energizar o rele (pino fisico LOW).

LiquidCrystal lcd(LCD_RS, LCD_EN, LCD_D4, LCD_D5, LCD_D6, LCD_D7);

struct Entradas {
  bool mag[N_MAG];       // true = sensor acionado
  bool opt[N_OPT];       // true = peca detectada
  bool start;
  bool stop;
  bool emergencia;      // true = emergencia ativa/circuito aberto
};

struct Saidas {
  bool pistao[N_PISTOES];
  bool vibrador[N_VIBRADORES];
  bool ledWork;
  bool ledStart;
  bool ledStop;
};

Entradas in;
Saidas out;

enum Modo : uint8_t { STANDBY, WORK, TESTE, EMERGENCIA, FALHA };
Modo modo = STANDBY;

enum EstadoWork : uint8_t {
  W_VALIDAR_HOME,
  W_AGUARDAR_PECAS,
  W_AVANCAR_TERMINAL,
  W_AVANCAR_PORCA,
  W_RECUAR_PARAFUSO,
  W_AVANCAR_PARAFUSADEIRA,
  W_ESPERAR_FIXACAO,
  W_RECUAR_PARAFUSADEIRA,
  W_AGUARDAR_PARAFUSO_HOME,
  W_RECUAR_EXTRATOR,
  W_ESPERAR_EXTRACAO,
  W_RETORNAR_EXTRATOR_PORCA,
  W_RECUAR_TERMINAL,
  W_FIM_CICLO
};
EstadoWork estadoWork = W_VALIDAR_HOME;

enum EstadoTeste : uint8_t { T_AGUARDAR_START, T_AVANCANDO, T_RETORNANDO, T_RECUPERANDO };
EstadoTeste estadoTeste = T_AGUARDAR_START;

enum TipoBotao : uint8_t { BOT_START, BOT_STOP };
struct BotaoDebounce {
  bool leituraBruta = false;
  bool estadoEstavel = false;
  uint32_t mudouEm = 0;
  bool eventoPressionado = false;
};

BotaoDebounce dbStart, dbStop;

const uint8_t pinosMag[N_MAG] = {
  SENSOR_MAG_AV_PARAF, SENSOR_MAG_RT_PARAF,
  SENSOR_MAG_AV_PORCA, SENSOR_MAG_RT_PORCA,
  SENSOR_MAG_AV_PARAFSA, SENSOR_MAG_RT_PARAFSA,
  SENSOR_MAG_AV_TERM, SENSOR_MAG_RT_TERM,
  SENSOR_MAG_AV_EXTRATOR, SENSOR_MAG_RT_EXTRATOR
};
const uint8_t pinosOpt[N_OPT] = {
  SENSOR_OPT_TERM_1, SENSOR_OPT_TERM_2, SENSOR_OPT_PARAF, SENSOR_OPT_PORCA
};
const uint8_t pinosPistao[N_PISTOES] = {
  PISTAO_TERM, PISTAO_PORCA, PISTAO_PARAF, PISTAO_PARAFSA, PISTAO_EXTRATOR
};
const uint8_t pinosVibrador[N_VIBRADORES] = {
  VIBRADOR_TERM_1, VIBRADOR_TERM_2, VIBRADOR_PARAF, VIBRADOR_PORCA
};
const uint8_t pinosIndicadores[3] = { LED_WORK, LED_START, LED_STOP };

const char* nomesPistoes[N_PISTOES] = {
  "TERMINAL", "PORCA", "PARAFUSO", "PARAFUSADEIRA", "EXTRATOR"
};

uint8_t indiceTeste = 0;
bool stopSolicitado = false;
bool cicloIniciado = false;
uint32_t instanteEstado = 0;
uint32_t inicioCiclo = 0;
uint32_t duracaoUltimoCiclo = 0;
uint32_t ciclosConcluidos = 0;
uint32_t falhas = 0;
uint32_t lcdAnterior = 0;
uint32_t serialAnterior = 0;
const char* textoFalha = "SEM FALHA";

// ---------------- VALIDACAO DO PINOUT ----------------
bool pinoutValido() {
  const uint8_t pinos[] = {
    SENSOR_MAG_AV_PARAF, SENSOR_MAG_RT_PARAF,
    SENSOR_MAG_AV_PORCA, SENSOR_MAG_RT_PORCA,
    SENSOR_MAG_AV_PARAFSA, SENSOR_MAG_RT_PARAFSA,
    SENSOR_MAG_AV_TERM, SENSOR_MAG_RT_TERM,
    SENSOR_MAG_AV_EXTRATOR, SENSOR_MAG_RT_EXTRATOR,
    SENSOR_OPT_TERM_1, SENSOR_OPT_TERM_2, SENSOR_OPT_PARAF, SENSOR_OPT_PORCA,
    BTN_START, BTN_STOP, BTN_EMG,
    PISTAO_PARAF, PISTAO_PORCA, PISTAO_PARAFSA, PISTAO_TERM, PISTAO_EXTRATOR,
    VIBRADOR_PARAF, VIBRADOR_PORCA, VIBRADOR_TERM_1, VIBRADOR_TERM_2,
    LED_WORK, LED_START, LED_STOP,
    LCD_RS, LCD_EN, LCD_D4, LCD_D5, LCD_D6, LCD_D7
  };
  const uint8_t n = sizeof(pinos) / sizeof(pinos[0]);
  for (uint8_t i = 0; i < n; ++i) {
    if (pinos[i] == 255 || pinos[i] > 69) return false;
    for (uint8_t j = i + 1; j < n; ++j) {
      if (pinos[i] == pinos[j]) return false;
    }
  }
  return true;
}

// ---------------- LEITURA DE ENTRADAS ----------------
void lerEntradas() {
  for (uint8_t i = 0; i < N_MAG; ++i) in.mag[i] = (digitalRead(pinosMag[i]) == LOW);
  for (uint8_t i = 0; i < N_OPT; ++i) in.opt[i] = (digitalRead(pinosOpt[i]) == LOW);
  in.emergencia = (digitalRead(BTN_EMG) == HIGH);
}

void atualizarBotao(BotaoDebounce& b, bool leituraAtiva) {
  b.eventoPressionado = false;
  if (leituraAtiva != b.leituraBruta) {
    b.leituraBruta = leituraAtiva;
    b.mudouEm = millis();
  }
  if ((uint32_t)(millis() - b.mudouEm) >= DEBOUNCE_MS &&
      b.estadoEstavel != b.leituraBruta) {
    b.estadoEstavel = b.leituraBruta;
    if (b.estadoEstavel) b.eventoPressionado = true;
  }
}

void processarBotoes() {
  atualizarBotao(dbStart, digitalRead(BTN_START) == LOW);
  atualizarBotao(dbStop, digitalRead(BTN_STOP) == LOW);
  in.start = dbStart.estadoEstavel;
  in.stop = dbStop.estadoEstavel;
}

// ---------------- SENSORES DE POSICAO ----------------
// Mapa de sensores magneticos:
// 0 AV parafuso, 1 RT parafuso,
// 2 AV porca, 3 RT porca,
// 4 AV parafusadeira, 5 RT parafusadeira,
// 6 AV terminal, 7 RT terminal,
// 8 AV extrator, 9 RT extrator.
//
// Posição natural/home:
// terminal recuado, porca recuada, parafuso avançado,
// parafusadeira recuada, extrator avançado.

bool terminalHome()       { return in.mag[7]; }
bool porcaHome()          { return in.mag[3]; }
bool parafusoHome()       { return in.mag[0]; }
bool parafusadeiraHome()  { return in.mag[5]; }
bool extratorHome()       { return in.mag[8]; }

bool terminalAvancado()      { return in.mag[6]; }
bool porcaAvancada()         { return in.mag[2]; }
bool parafusoRecuado()       { return in.mag[1]; }
bool parafusadeiraAvancada() { return in.mag[4]; }
bool extratorRecuado()       { return in.mag[9]; }

bool todosHome() {
  return terminalHome() && porcaHome() && parafusoHome() &&
         parafusadeiraHome() && extratorHome();
}

// IMPORTANTE: os opticos so sao interpretados como disponibilidade
// no estado W_AGUARDAR_PECAS, depois de confirmar TODOS os pistoes em HOME.
// Durante movimentos, os opticos podem ser obstruidos pelo proprio cilindro
// e NAO participam das transicoes do ciclo.
bool todasPecasDisponiveis() {
  return in.opt[0] && in.opt[1] && in.opt[2] && in.opt[3];
}

// ---------------- SAIDAS ----------------
void limparSaidasLogicas() {
  for (uint8_t i = 0; i < N_PISTOES; ++i) out.pistao[i] = false;
  for (uint8_t i = 0; i < N_VIBRADORES; ++i) out.vibrador[i] = false;
  out.ledWork = out.ledStart = out.ledStop = false;
}

void desligarAtuadores() {
  for (uint8_t i = 0; i < N_PISTOES; ++i) out.pistao[i] = false;
  for (uint8_t i = 0; i < N_VIBRADORES; ++i) out.vibrador[i] = false;
}

void aplicarRele(uint8_t pino, bool ligado) {
  digitalWrite(pino, ligado ? LOW : HIGH); // rele ativo em LOW
}

void escreverSaidas() {
  for (uint8_t i = 0; i < N_PISTOES; ++i) aplicarRele(pinosPistao[i], out.pistao[i]);
  for (uint8_t i = 0; i < N_VIBRADORES; ++i) aplicarRele(pinosVibrador[i], out.vibrador[i]);
  aplicarRele(LED_WORK, out.ledWork);
  aplicarRele(LED_START, out.ledStart);
  aplicarRele(LED_STOP, out.ledStop);
}

// ---------------- UTILITARIOS DE ESTADO ----------------
void mudarEstadoWork(EstadoWork novo) {
  estadoWork = novo;
  instanteEstado = millis();
}

void mudarEstadoTeste(EstadoTeste novo) {
  estadoTeste = novo;
  instanteEstado = millis();
}

bool tempoDecorrido(uint32_t ms) {
  return (uint32_t)(millis() - instanteEstado) >= ms;
}

void entrarFalha(const char* motivo) {
  textoFalha = motivo;
  ++falhas;
  modo = FALHA;
  desligarAtuadores();
}

bool aguardarSensor(bool confirmado, const char* falhaTimeout) {
  if (confirmado) return true;
  if (tempoDecorrido(TEMPO_MOVIMENTO_MS)) entrarFalha(falhaTimeout);
  return false;
}

// ---------------- VIBRADORES ----------------
void controlarVibradores() {
  // Vibradores so funcionam com TODOS os pistoes em suas posicoes naturais.
  if (!todosHome()) return;

  // A ordem dos opticos: terminal 1, terminal 2, parafuso, porca.
  // O vibrador correspondente liga quando nao ha peca.
  out.vibrador[0] = !in.opt[0]; // terminal 1
  out.vibrador[1] = !in.opt[1]; // terminal 2
  out.vibrador[2] = !in.opt[2]; // parafuso
  out.vibrador[3] = !in.opt[3]; // porca
}

// ---------------- CICLO WORK ----------------
void executarWork() {
  out.ledWork = true;
  out.ledStop = stopSolicitado;

  switch (estadoWork) {
    case W_VALIDAR_HOME:
      desligarAtuadores();
      if (todosHome()) mudarEstadoWork(W_AGUARDAR_PECAS);
      else if (tempoDecorrido(TEMPO_MOVIMENTO_MS)) entrarFalha("HOME INICIAL");
      break;

    case W_AGUARDAR_PECAS:
      desligarAtuadores();
      controlarVibradores();
      // Os quatro opticos devem detectar pecas simultaneamente.
      // Esta verificacao so ocorre com todos os pistoes em HOME.
      if (todosHome() && todasPecasDisponiveis()) {
        inicioCiclo = millis();
        cicloIniciado = true;
        mudarEstadoWork(W_AVANCAR_TERMINAL);
      }
      break;

    case W_AVANCAR_TERMINAL:
      out.pistao[0] = true; // terminal avanca
      if (aguardarSensor(terminalAvancado(), "TERMINAL AVANCO"))
        mudarEstadoWork(W_AVANCAR_PORCA);
      break;

    case W_AVANCAR_PORCA:
      out.pistao[0] = true;
      out.pistao[1] = true; // porca avanca
      if (aguardarSensor(porcaAvancada(), "PORCA AVANCO"))
        mudarEstadoWork(W_RECUAR_PARAFUSO);
      break;

    case W_RECUAR_PARAFUSO:
      out.pistao[0] = true;
      out.pistao[1] = true;
      out.pistao[2] = true; // parafuso recua ao energizar
      if (aguardarSensor(parafusoRecuado(), "PARAFUSO RECUO"))
        mudarEstadoWork(W_AVANCAR_PARAFUSADEIRA);
      break;

    case W_AVANCAR_PARAFUSADEIRA:
      out.pistao[0] = true;
      out.pistao[1] = true;
      out.pistao[2] = true;
      out.pistao[3] = true; // parafusadeira avanca
      if (aguardarSensor(parafusadeiraAvancada(), "CHAVE AVANCO"))
        mudarEstadoWork(W_ESPERAR_FIXACAO);
      break;

    case W_ESPERAR_FIXACAO:
      out.pistao[0] = true;
      out.pistao[1] = true;
      out.pistao[2] = true;
      out.pistao[3] = true;
      if (tempoDecorrido(TEMPO_ESPERA_MS))
        mudarEstadoWork(W_RECUAR_PARAFUSADEIRA);
      break;

    case W_RECUAR_PARAFUSADEIRA:
      out.pistao[0] = true;
      out.pistao[1] = true;
      out.pistao[2] = true;
      // Solenoide da parafusadeira desligado: retorna.
      if (aguardarSensor(parafusadeiraHome(), "CHAVE RETORNO"))
        mudarEstadoWork(W_AGUARDAR_PARAFUSO_HOME);
      break;

    case W_AGUARDAR_PARAFUSO_HOME:
      out.pistao[0] = true;
      out.pistao[1] = true;
      // Solenoide do parafuso desligado: avanca naturalmente.
      if (aguardarSensor(parafusoHome(), "PARAFUSO HOME"))
        mudarEstadoWork(W_RECUAR_EXTRATOR);
      break;

    case W_RECUAR_EXTRATOR:
      out.pistao[0] = true;
      out.pistao[1] = true;
      out.pistao[4] = true; // extrator recua
      if (aguardarSensor(extratorRecuado(), "EXTRATOR RECUO"))
        mudarEstadoWork(W_ESPERAR_EXTRACAO);
      break;

    case W_ESPERAR_EXTRACAO:
      out.pistao[0] = true;
      out.pistao[1] = true;
      out.pistao[4] = true;
      if (tempoDecorrido(TEMPO_ESPERA_MS))
        mudarEstadoWork(W_RETORNAR_EXTRATOR_PORCA);
      break;

    case W_RETORNAR_EXTRATOR_PORCA:
      // Terminal continua avancado. Porca e extrator retornam
      // naturalmente quando seus solenoides ficam desligados.
      out.pistao[0] = true;
      if (aguardarSensor(extratorHome() && porcaHome(), "PORCA/EXTRATOR HOME"))
        mudarEstadoWork(W_RECUAR_TERMINAL);
      break;

    case W_RECUAR_TERMINAL:
      // Solenoide do terminal desligado: retorna.
      if (aguardarSensor(terminalHome(), "TERMINAL RETORNO"))
        mudarEstadoWork(W_FIM_CICLO);
      break;

    case W_FIM_CICLO:
      desligarAtuadores();
      ++ciclosConcluidos;
      if (cicloIniciado) duracaoUltimoCiclo = millis() - inicioCiclo;
      cicloIniciado = false;
      if (stopSolicitado) {
        modo = STANDBY;
        stopSolicitado = false;
        estadoWork = W_VALIDAR_HOME;
      } else {
        mudarEstadoWork(W_VALIDAR_HOME);
      }
      break;
  }
}

// ---------------- MODO TESTE ----------------
// Sequencia individual: terminal, porca, parafuso, parafusadeira, extrator.
// Cada START inicia o teste do proximo pistao.
// Cada pistao retorna a HOME automaticamente antes de liberar o proximo.
bool sensorDestinoTeste(uint8_t i) {
  switch (i) {
    case 0: return terminalAvancado();
    case 1: return porcaAvancada();
    case 2: return parafusoRecuado();
    case 3: return parafusadeiraAvancada();
    case 4: return extratorRecuado();
    default: return false;
  }
}

bool sensorHomeTeste(uint8_t i) {
  switch (i) {
    case 0: return terminalHome();
    case 1: return porcaHome();
    case 2: return parafusoHome();
    case 3: return parafusadeiraHome();
    case 4: return extratorHome();
    default: return false;
  }
}

void executarTeste() {
  switch (estadoTeste) {
    case T_AGUARDAR_START:
      if (dbStart.eventoPressionado && todosHome()) {
        mudarEstadoTeste(T_AVANCANDO);
      }
      break;

    case T_AVANCANDO:
      out.pistao[indiceTeste] = true;
      if (aguardarSensor(sensorDestinoTeste(indiceTeste), "TESTE: FALHA AVANCO"))
        mudarEstadoTeste(T_RETORNANDO);
      break;

    case T_RETORNANDO:
      // Saida do pistao fica false: retorna a posicao natural.
      if (aguardarSensor(sensorHomeTeste(indiceTeste), "TESTE: FALHA RETORNO")) {
        indiceTeste = (indiceTeste + 1) % N_PISTOES;
        mudarEstadoTeste(T_AGUARDAR_START);
      }
      break;

    case T_RECUPERANDO:
      // O teste so move um pistao por vez. Desenergizar a valvula
      // solicita retorno natural; aguarda confirmacao de TODOS em HOME.
      desligarAtuadores();
      if (todosHome()) {
        modo = STANDBY;
        indiceTeste = 0;
        estadoTeste = T_AGUARDAR_START;
      } else if (tempoDecorrido(TEMPO_MOVIMENTO_MS)) {
        entrarFalha("TESTE: NAO RETORNOU");
      }
      break;
  }
}

// ---------------- EMERGENCIA E FALHA ----------------
void executarEmergencia() {
  desligarAtuadores();
  out.ledStop = true;
  // Requer emergencia liberada e novo pressionamento de STOP.
  // Tambem exige confirmacao de todos os pistoes na posicao natural.
  if (!in.emergencia && dbStop.eventoPressionado && todosHome()) {
    modo = STANDBY;
    stopSolicitado = false;
    cicloIniciado = false;
    estadoWork = W_VALIDAR_HOME;
    estadoTeste = T_AGUARDAR_START;
  }
}

void executarFalha() {
  desligarAtuadores();
  out.ledStop = true;
  // Falha permanece travada ate STOP e todos os pistoes em HOME.
  if (dbStop.eventoPressionado && todosHome()) {
    modo = STANDBY;
    textoFalha = "SEM FALHA";
    stopSolicitado = false;
    cicloIniciado = false;
    estadoWork = W_VALIDAR_HOME;
    estadoTeste = T_AGUARDAR_START;
  }
}

void executarMaquina() {
  limparSaidasLogicas();

  // Emergencia tem prioridade sobre qualquer modo.
  if (in.emergencia) modo = EMERGENCIA;

  switch (modo) {
    case STANDBY:
      out.ledStart = true;
      // Comando simultaneo START + STOP entra no teste.
      if (in.start && in.stop) {
        if (todosHome()) {
          modo = TESTE;
          indiceTeste = 0;
          estadoTeste = T_AGUARDAR_START;
        } else {
          entrarFalha("PISTOES FORA HOME");
        }
      } else if (dbStart.eventoPressionado) {
        modo = WORK;
        stopSolicitado = false;
        cicloIniciado = false;
        mudarEstadoWork(W_VALIDAR_HOME);
      }
      break;

    case WORK:
      if (dbStop.eventoPressionado) {
        stopSolicitado = true;
        // Se ainda nao ha ciclo em execucao, para na espera.
        if (estadoWork == W_VALIDAR_HOME || estadoWork == W_AGUARDAR_PECAS) {
          modo = STANDBY;
          stopSolicitado = false;
          cicloIniciado = false;
        }
      }
      if (modo == WORK) executarWork();
      break;

    case TESTE:
      if (dbStop.eventoPressionado) {
        mudarEstadoTeste(T_RECUPERANDO);
      }
      if (modo == TESTE) executarTeste();
      break;

    case EMERGENCIA:
      executarEmergencia();
      break;

    case FALHA:
      executarFalha();
      break;
  }
}

// ---------------- LCD ----------------
void imprimirLinha(uint8_t linha, const char* texto) {
  lcd.setCursor(0, linha);
  uint8_t i = 0;
  while (texto[i] != '\0' && i < 20) lcd.print(texto[i++]);
  while (i++ < 20) lcd.print(' ');
}

const char* nomeEstadoWork() {
  switch (estadoWork) {
    case W_VALIDAR_HOME: return "VALIDANDO HOME";
    case W_AGUARDAR_PECAS: return "AGUARDANDO PECAS";
    case W_AVANCAR_TERMINAL: return "AVANCAR TERMINAL";
    case W_AVANCAR_PORCA: return "AVANCAR PORCA";
    case W_RECUAR_PARAFUSO: return "RECUAR PARAFUSO";
    case W_AVANCAR_PARAFUSADEIRA: return "AVANCAR CHAVE";
    case W_ESPERAR_FIXACAO: return "TEMPO FIXACAO";
    case W_RECUAR_PARAFUSADEIRA: return "RECUAR CHAVE";
    case W_AGUARDAR_PARAFUSO_HOME: return "PARAFUSO HOME";
    case W_RECUAR_EXTRATOR: return "RECUAR EXTRATOR";
    case W_ESPERAR_EXTRACAO: return "TEMPO EXTRACAO";
    case W_RETORNAR_EXTRATOR_PORCA: return "RETORNO PORCA";
    case W_RECUAR_TERMINAL: return "RECUAR TERMINAL";
    case W_FIM_CICLO: return "FIM DE CICLO";
    default: return "ESTADO INVALIDO";
  }
}

void atualizarLCD() {
  if ((uint32_t)(millis() - lcdAnterior) < LCD_INTERVAL_MS) return;
  lcdAnterior = millis();

  char linha[21];
  switch (modo) {
    case STANDBY:
      imprimirLinha(0, "STANDBY - PRONTO");
      imprimirLinha(1, "AGUARDANDO COMANDO");
      snprintf(linha, sizeof(linha), "CICLOS: %lu", (unsigned long)ciclosConcluidos);
      imprimirLinha(2, linha);
      snprintf(linha, sizeof(linha), "FALHAS: %lu", (unsigned long)falhas);
      imprimirLinha(3, linha);
      break;

    case WORK: {
      imprimirLinha(0, stopSolicitado ? "WORK - PARADA PEDIDA" : "WORK - PRODUCAO");
      imprimirLinha(1, nomeEstadoWork());
      uint32_t t = cicloIniciado ? millis() - inicioCiclo : 0;
      snprintf(linha, sizeof(linha), "TEMPO %02lu:%02lu.%02lu",
               (unsigned long)(t / 60000UL),
               (unsigned long)((t / 1000UL) % 60UL),
               (unsigned long)((t % 1000UL) / 10UL));
      imprimirLinha(2, linha);
      snprintf(linha, sizeof(linha), "CICLOS: %lu", (unsigned long)ciclosConcluidos);
      imprimirLinha(3, linha);
      break;
    }

    case TESTE: {
      imprimirLinha(0, "MODO TESTE");
      snprintf(linha, sizeof(linha), "%s", nomesPistoes[indiceTeste]);
      // linha 1 identifica pistao e etapa
      if (estadoTeste == T_AGUARDAR_START) {
        strncat(linha, " - START", sizeof(linha) - strlen(linha) - 1);
      } else if (estadoTeste == T_AVANCANDO) {
        strncat(linha, " - AVANCANDO", sizeof(linha) - strlen(linha) - 1);
      } else if (estadoTeste == T_RETORNANDO) {
        strncat(linha, " - RETORNANDO", sizeof(linha) - strlen(linha) - 1);
      } else {
        snprintf(linha, sizeof(linha), "RETORNO STOP");
      }
      imprimirLinha(1, linha);

      // 17 entradas: 10 magneticos + 4 opticos + 3 botoes.
      char bitsIn[18];
      uint8_t p = 0;
      for (uint8_t i = 0; i < N_MAG; ++i) bitsIn[p++] = in.mag[i] ? '1' : '0';
      for (uint8_t i = 0; i < N_OPT; ++i) bitsIn[p++] = in.opt[i] ? '1' : '0';
      bitsIn[p++] = in.start ? '1' : '0';
      bitsIn[p++] = in.stop ? '1' : '0';
      bitsIn[p++] = in.emergencia ? '1' : '0';
      bitsIn[p] = '\0';
      snprintf(linha, sizeof(linha), "I:%s", bitsIn);
      imprimirLinha(2, linha);

      // 12 saidas: 5 pistoes + 4 vibradores + 3 sinalizadores.
      char bitsOut[13];
      p = 0;
      for (uint8_t i = 0; i < N_PISTOES; ++i) bitsOut[p++] = out.pistao[i] ? '1' : '0';
      for (uint8_t i = 0; i < N_VIBRADORES; ++i) bitsOut[p++] = out.vibrador[i] ? '1' : '0';
      bitsOut[p++] = out.ledWork ? '1' : '0';
      bitsOut[p++] = out.ledStart ? '1' : '0';
      bitsOut[p++] = out.ledStop ? '1' : '0';
      bitsOut[p] = '\0';
      snprintf(linha, sizeof(linha), "O:%s", bitsOut);
      imprimirLinha(3, linha);
      break;
    }

    case EMERGENCIA:
      imprimirLinha(0, "!!! EMERGENCIA !!!");
      imprimirLinha(1, "SAIDAS DESLIGADAS");
      imprimirLinha(2, in.emergencia ? "LIBERE EMERGENCIA" : "EMERG. LIBERADA");
      imprimirLinha(3, "PRESSIONE STOP");
      break;

    case FALHA:
      imprimirLinha(0, "!!! FALHA !!!");
      imprimirLinha(1, textoFalha);
      imprimirLinha(2, "MAQUINA BLOQUEADA");
      imprimirLinha(3, "STOP: RESET SEGURO");
      break;
  }
}

// ---------------- SERIAL DIAGNOSTICO ----------------
void imprimirDiagnosticoSerial() {
  if (modo != TESTE) return;
  if ((uint32_t)(millis() - serialAnterior) < SERIAL_INTERVAL_MS) return;
  serialAnterior = millis();

  Serial.print(F("IN: "));
  for (uint8_t i = 0; i < N_MAG; ++i) Serial.print(in.mag[i] ? '1' : '0');
  for (uint8_t i = 0; i < N_OPT; ++i) Serial.print(in.opt[i] ? '1' : '0');
  Serial.print(in.start ? '1' : '0');
  Serial.print(in.stop ? '1' : '0');
  Serial.println(in.emergencia ? '1' : '0');

  Serial.print(F("OUT: "));
  for (uint8_t i = 0; i < N_PISTOES; ++i) Serial.print(out.pistao[i] ? '1' : '0');
  for (uint8_t i = 0; i < N_VIBRADORES; ++i) Serial.print(out.vibrador[i] ? '1' : '0');
  Serial.print(out.ledWork ? '1' : '0');
  Serial.print(out.ledStart ? '1' : '0');
  Serial.println(out.ledStop ? '1' : '0');
}

// ---------------- INICIALIZACAO ----------------
void configurarEntradas() {
  for (uint8_t i = 0; i < N_MAG; ++i) pinMode(pinosMag[i], INPUT_PULLUP);
  for (uint8_t i = 0; i < N_OPT; ++i) pinMode(pinosOpt[i], INPUT_PULLUP);
  pinMode(BTN_START, INPUT_PULLUP);
  pinMode(BTN_STOP, INPUT_PULLUP);
  pinMode(BTN_EMG, INPUT_PULLUP);
}

void configurarSaidas() {
  // Coloca nivel OFF antes de habilitar a saida.
  for (uint8_t i = 0; i < N_PISTOES; ++i) {
    digitalWrite(pinosPistao[i], HIGH);
    pinMode(pinosPistao[i], OUTPUT);
  }
  for (uint8_t i = 0; i < N_VIBRADORES; ++i) {
    digitalWrite(pinosVibrador[i], HIGH);
    pinMode(pinosVibrador[i], OUTPUT);
  }
  for (uint8_t i = 0; i < 3; ++i) {
    digitalWrite(pinosIndicadores[i], HIGH);
    pinMode(pinosIndicadores[i], OUTPUT);
  }
}

void setup() {
  Serial.begin(115200);

  if (!pinoutValido()) {
    Serial.println(F("PINOUT INVALIDO: substitua todos os 255 por pinos unicos."));
    while (true) { /* bloqueado ate corrigir pinout */ }
  }

  configurarSaidas();
  configurarEntradas();

  lcd.begin(20, 4);
  lcd.clear();

  // Inicializa debounce com o estado atual para evitar evento falso no boot.
  dbStart.leituraBruta = dbStart.estadoEstavel = (digitalRead(BTN_START) == LOW);
  dbStop.leituraBruta = dbStop.estadoEstavel = (digitalRead(BTN_STOP) == LOW);
  dbStart.mudouEm = dbStop.mudouEm = millis();

  lerEntradas();
  if (in.emergencia) modo = EMERGENCIA;

  limparSaidasLogicas();
  atualizarLCD();
}

void loop() {
  lerEntradas();
  processarBotoes();
  executarMaquina();
  escreverSaidas();
  atualizarLCD();
  imprimirDiagnosticoSerial();
}
