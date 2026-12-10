/*
  Exoesqueleto de mano (guante) - control desde el PC por USB
  TFG Mecatronica Industrial

  Igual que la version del boton, pero ademas acepta ordenes por el puerto serie
  (115200 baudios, una orden por linea). La pagina de control las manda sola,
  pero tambien se pueden escribir a mano en el monitor serie de Arduino:

    C           cerrar todos los dedos
    A           abrir todos
    P           parar donde esten
    D i v       mover el dedo i (0 pulgar ... 4 menique) al v % (0 = abierto, 100 = cerrado)
    M v0 v1 v2 v3 v4   los cinco dedos a la vez, en %
    V ms        velocidad: milisegundos por grado (2 rapido ... 30 lento)
    L i ab ce   cambiar los angulos de abierto y cerrado del dedo i (para calibrar)
    ?           pedir estado

  El Arduino contesta:
    S p0 p1 p2 p3 p4    posicion de cada dedo en %, cada 100 ms mientras se mueve
    OK ... / ERR ...    si ha entendido la orden o no

  El boton de D2 sigue funcionando: cada pulsacion abre o cierra.
*/

#include <Servo.h>

const byte NUM_DEDOS = 5;
//                               pulgar indice corazon anular menique
const byte PIN_SERVO[NUM_DEDOS] = {  3,     5,     6,     9,    10 };
const byte PIN_BOTON = 2;

// Angulos de cada servo. Se ajustan con el guante puesto (con la orden L desde la pagina
// y luego se copian aqui para que se queden guardados).
int angAbierto[NUM_DEDOS] = {  10,  10,  10,  10,  10 };
int angCerrado[NUM_DEDOS] = { 140, 170, 170, 165, 150 };

unsigned long msPorGrado = 8;            // mas alto = mas lento
const unsigned long ANTIRREBOTE_MS = 40;
const unsigned long MS_INFORME = 100;

Servo servo[NUM_DEDOS];
int angActual[NUM_DEDOS];
int angObjetivo[NUM_DEDOS];
bool cerrada = false;

bool botonAnterior = HIGH;
unsigned long tCambioBoton = 0;
unsigned long tUltimoPaso = 0;
unsigned long tUltimoInforme = 0;
bool hayMovimiento = false;

char linea[48];
byte largo = 0;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BOTON, INPUT_PULLUP);

  // Arranca con la mano abierta, encendiendo un servo detras de otro
  for (byte i = 0; i < NUM_DEDOS; i++) {
    angActual[i] = angAbierto[i];
    angObjetivo[i] = angAbierto[i];
    servo[i].write(angActual[i]);
    servo[i].attach(PIN_SERVO[i]);
    delay(200);
  }
  Serial.println("LISTO guante v2");
  informar();
}

void loop() {
  leerBoton();
  leerSerie();
  moverPocoAPoco();

  if (hayMovimiento && millis() - tUltimoInforme > MS_INFORME) informar();
}

// ---------- conversiones ----------

int porcentajeAAngulo(byte i, int p) {
  p = constrain(p, 0, 100);
  return angAbierto[i] + (long)(angCerrado[i] - angAbierto[i]) * p / 100;
}

int anguloAPorcentaje(byte i) {
  int rango = angCerrado[i] - angAbierto[i];
  if (rango == 0) return 0;
  return constrain((long)(angActual[i] - angAbierto[i]) * 100 / rango, 0, 100);
}

void informar() {
  tUltimoInforme = millis();
  Serial.print("S");
  for (byte i = 0; i < NUM_DEDOS; i++) {
    Serial.print(' ');
    Serial.print(anguloAPorcentaje(i));
  }
  Serial.println();
}

// ---------- acciones ----------

void cerrar() {
  for (byte i = 0; i < NUM_DEDOS; i++) angObjetivo[i] = angCerrado[i];
  cerrada = true;
}

void abrir() {
  for (byte i = 0; i < NUM_DEDOS; i++) angObjetivo[i] = angAbierto[i];
  cerrada = false;
}

void parar() {
  for (byte i = 0; i < NUM_DEDOS; i++) angObjetivo[i] = angActual[i];
}

// ---------- boton ----------

void leerBoton() {
  bool lectura = digitalRead(PIN_BOTON);
  if (lectura != botonAnterior && millis() - tCambioBoton > ANTIRREBOTE_MS) {
    tCambioBoton = millis();
    botonAnterior = lectura;
    if (lectura == LOW) {
      if (cerrada) abrir();
      else cerrar();
    }
  }
}

// ---------- puerto serie ----------

void leerSerie() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      linea[largo] = '\0';
      if (largo > 0) ejecutar(linea);
      largo = 0;
    } else if (largo < sizeof(linea) - 1) {
      linea[largo++] = c;
    }
  }
}

void ejecutar(char *orden) {
  char tipo = toupper(orden[0]);
  int v[6];
  int n = leerNumeros(orden + 1, v, 6);

  switch (tipo) {
    case 'C': cerrar(); Serial.println("OK C"); break;
    case 'A': abrir();  Serial.println("OK A"); break;
    case 'P': parar();  Serial.println("OK P"); break;
    case '?': informar(); break;

    case 'D':
      if (n == 2 && v[0] >= 0 && v[0] < NUM_DEDOS) {
        angObjetivo[v[0]] = porcentajeAAngulo(v[0], v[1]);
        Serial.println("OK D");
      } else Serial.println("ERR D i v");
      break;

    case 'M':
      if (n == NUM_DEDOS) {
        for (byte i = 0; i < NUM_DEDOS; i++) angObjetivo[i] = porcentajeAAngulo(i, v[i]);
        Serial.println("OK M");
      } else Serial.println("ERR M v0 v1 v2 v3 v4");
      break;

    case 'V':
      if (n == 1) {
        msPorGrado = constrain(v[0], 2, 30);
        Serial.println("OK V");
      } else Serial.println("ERR V ms");
      break;

    case 'L':
      if (n == 3 && v[0] >= 0 && v[0] < NUM_DEDOS) {
        angAbierto[v[0]] = constrain(v[1], 0, 180);
        angCerrado[v[0]] = constrain(v[2], 0, 180);
        Serial.println("OK L");
      } else Serial.println("ERR L i abierto cerrado");
      break;

    default:
      Serial.println("ERR orden desconocida");
  }
}

// Saca hasta 'max' numeros enteros de un texto tipo " 2 75"
int leerNumeros(char *s, int *v, int max) {
  int n = 0;
  while (*s && n < max) {
    while (*s == ' ') s++;
    if (!*s) break;
    v[n++] = atoi(s);
    while (*s && *s != ' ') s++;
  }
  return n;
}

// ---------- movimiento ----------

void moverPocoAPoco() {
  if (millis() - tUltimoPaso < msPorGrado) return;
  tUltimoPaso = millis();
  bool algoSeMovio = false;
  for (byte i = 0; i < NUM_DEDOS; i++) {
    if (angActual[i] < angObjetivo[i]) angActual[i]++;
    else if (angActual[i] > angObjetivo[i]) angActual[i]--;
    else continue;
    servo[i].write(angActual[i]);
    algoSeMovio = true;
  }
  if (hayMovimiento && !algoSeMovio) informar();   // ultimo informe al llegar
  hayMovimiento = algoSeMovio;
}
