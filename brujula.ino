#include <Wire.h>
#include <EEPROM.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_PCD8544.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BNO055.h>

// Pines para Nokia 5110 (PCD8544): CLK, DIN, DC, CE, RST
// Libres frente al encoder (3, 4, 5) y al bus I2C del BNO055 (A4, A5)
Adafruit_PCD8544 display = Adafruit_PCD8544(13, 11, 6, 7, 8);
Adafruit_BNO055 bno = Adafruit_BNO055(55, 0x28);

// Pines del Encoder Rotativo
const int PIN_CLK = 3;
const int PIN_DT  = 4;
const int PIN_SW  = 5;

int ultimoEstadoCLK;
int headingBug = 0;               // Rumbo objetivo seleccionado (0-359)
float declinacionMagnetica = 1.5; // Ajustar según carta aeronáutica local
float offsetDesvio = 0.0;         // Corrección de desvío guardada en EEPROM

unsigned long tiempoPulsacion = 0;
bool botonPresionado = false;

void imprimirTresDigitos(int valor) {
  if (valor < 100) display.print("0");
  if (valor < 10) display.print("0");
  display.print(valor);
}

void setup() {
  pinMode(PIN_CLK, INPUT_PULLUP);
  pinMode(PIN_DT, INPUT_PULLUP);
  pinMode(PIN_SW, INPUT_PULLUP);
  ultimoEstadoCLK = digitalRead(PIN_CLK);

  // Recuperar offset de desvío guardado previamente (dirección 0)
  EEPROM.get(0, offsetDesvio);
  if (isnan(offsetDesvio) || offsetDesvio < -180.0 || offsetDesvio > 180.0) {
    offsetDesvio = 0.0;
  }

  Wire.begin();

  display.begin();
  display.setContrast(58); // Ajustar entre ~40 y 70 según el módulo
  display.clearDisplay();
  display.setTextColor(BLACK);
  display.setTextWrap(false);

  if (!bno.begin()) {
    mostrarMensaje("ERR BNO055");
    while (1);
  }
  bno.setExtCrystalUse(true);
}

void loop() {
  // 1. Leer giro del encoder para mover el Heading Bug
  int estadoCLK = digitalRead(PIN_CLK);
  if (estadoCLK != ultimoEstadoCLK && estadoCLK == LOW) {
    if (digitalRead(PIN_DT) != estadoCLK) {
      headingBug = (headingBug + 1) % 360;
    } else {
      headingBug = (headingBug - 1 + 360) % 360;
    }
  }
  ultimoEstadoCLK = estadoCLK;

  // 2. Leer sensor magnético compensado por inclinación
  sensors_event_t event;
  bno.getEvent(&event);
  float rumbo = event.orientation.x + declinacionMagnetica + offsetDesvio;
  while (rumbo < 0) rumbo += 360.0;
  while (rumbo >= 360.0) rumbo -= 360.0;
  int rumboInt = round(rumbo) % 360;

  // 3. Gestión del pulsador del encoder
  if (digitalRead(PIN_SW) == LOW) {
    if (!botonPresionado) {
      botonPresionado = true;
      tiempoPulsacion = millis();
    } else if (millis() - tiempoPulsacion > 2500) {
      // PULSACIÓN LARGA (2.5s): Calibrar Norte actual y guardar en EEPROM
      offsetDesvio = -(event.orientation.x + declinacionMagnetica);
      EEPROM.put(0, offsetDesvio);
      mostrarMensaje("NORTE OK");
      botonPresionado = false;
      delay(1000);
    }
  } else if (botonPresionado) {
    // PULSACIÓN CORTA: Sincronizar Heading Bug al rumbo actual
    if (millis() - tiempoPulsacion < 2500) {
      headingBug = rumboInt;
    }
    botonPresionado = false;
  }

  dibujarInstrumento(rumboInt);
}

void dibujarInstrumento(int rumboInt) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(BLACK);

  // Línea de fe fija central (x = 42 en pantalla de 84 px de ancho)
  display.fillTriangle(42, 14, 39, 19, 45, 19, BLACK);
  display.drawLine(0, 20, 83, 20, BLACK);

  // Cinta de rumbo deslizante (~2 píxeles por grado, ventana de -21 a +21 grados)
  for (int offset = -21; offset <= 21; offset++) {
    int marca = (rumboInt + offset + 360) % 360;
    int x = 42 + (offset * 2);

    // Dibujar el Heading Bug si coincide con esta marca
    if (marca == headingBug) {
      display.drawRect(x - 3, 14, 7, 5, BLACK);
    }

    if (marca % 10 == 0) {
      display.drawLine(x, 8, x, 13, BLACK);
      if (offset >= -18 && offset <= 18) {
        display.setCursor(x - 3, 0);
        if (marca == 0) display.print("N");
        else if (marca == 90) display.print("E");
        else if (marca == 180) display.print("S");
        else if (marca == 270) display.print("W");
        else {
          int dec = marca / 10;
          if (dec < 10) display.print("0");
          display.print(dec);
        }
      }
    } else if (marca % 5 == 0) {
      display.drawLine(x, 10, x, 13, BLACK);
    }
  }

  // Lectura digital principal (tamaño 2: 3 dígitos ocupan ~36 px de ancho)
  display.setTextSize(2);
  display.setCursor(24, 22);
  imprimirTresDigitos(rumboInt);

  // Línea separadora inferior y fila HDG / REC (y = 40..47)
  display.drawLine(0, 39, 83, 39, BLACK);
  display.setTextSize(1);

  display.setCursor(0, 40);
  display.print("H:");
  imprimirTresDigitos(headingBug);

  int reciproco = (rumboInt + 180) % 360;
  display.setCursor(45, 40);
  display.print("R:");
  imprimirTresDigitos(reciproco);

  display.display();
}

void mostrarMensaje(const char* texto) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(BLACK);
  display.setCursor(10, 20);
  display.print(texto);
  display.display();
}
