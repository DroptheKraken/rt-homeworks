// Device-ul IoT din tema 01, de data aceasta pe un ESP32-C3 Super Mini.
//
// Aceeași logică și același protocol ca device-simulator din tema 01, cu trei
// taskuri FreeRTOS în loc de trei thread-uri Java:
//
//   task periodic --(coada de alarme)--> task sporadic
//        |                                     |
//        +---- telemetry ---> MQTT <--- alarm -+
//                              |
//                          commands --> command_received() --(coada de comenzi)--> task aperiodic ---> status
//
// Gata implementate (nu trebuie modificate):
//   config.h         setările: Wi-Fi, broker, STUDENT, valorile inițiale; DEVICE_ID
//                    se citește din adresa MAC a plăcii
//   connection.h/cpp Wi-Fi, ora exactă (SNTP), clientul MQTT, mqtt_publish(), epoch_ms()
//
// Așa cum este, schița se conectează la Wi-Fi și la broker și afișează pe
// Serial comenzile primite. Taskurile le scrieți voi: TODO 0 ... TODO 3.
// Exemplele de pornire sunt în laboratorul 0 din rt-labs-esp32c3; vezi
// exemple/README.md din folderul temei.
//
// Placa: ESP32C3 Dev Module, USB CDC On Boot: Enabled. Serial Monitor: 115200 baud.

#include "config.h"
#include "connection.h"

// Temperatura cipului, în °C, de la senzorul intern al ESP32-C3.
// Este temperatura siliciului, nu a camerei: imediat după pornirea Wi-Fi-ului
// poate fi în jur de 50 °C, apoi scade în câteva minute spre 35-40 °C.
// Rezoluția este de aproximativ 1 °C. Ca să provocați alarme, puneți pragul
// cu SET_THRESHOLD cu un grad sub valoarea citită.
float read_temperature(void) {
    return temperatureRead();
}

// Perioada și pragul: citite de taskul periodic, modificate de taskul aperiodic.
volatile uint32_t periodMs = PERIOD_MS_INITIAL;
volatile float threshold = THRESHOLD_INITIAL;

// Elementele cozilor se copiază prin valoare (xQueueSend copiază structura).
struct AlarmEvent {
    float temp;
    float prag;   // pragul din momentul detectării
};

struct Command {
    char text[COMMAND_MAX_LEN];
};

QueueHandle_t alarmQueue = NULL;
QueueHandle_t commandQueue = NULL;

// TASK PERIODIC: citește senzorul și publică telemetria, pe grila r_k = r_0 + kT.
void periodic_task(void* param) {
    TickType_t last = xTaskGetTickCount();

    for (;;) {
        float t = read_temperature();
        float prag = threshold;

        char mesaj[96];
        snprintf(mesaj, sizeof(mesaj), "%s;%lld;%.2f", DEVICE_ID, (long long)epoch_ms(), t);
        mqtt_publish("telemetry", mesaj);
        Serial.printf("[periodic] %s\n", mesaj);

        if (t > prag) {
            AlarmEvent ev = { t, prag };
            if (xQueueSend(alarmQueue, &ev, 0) != pdTRUE) {
                Serial.println("[periodic] coada de alarme plina, eveniment pierdut");
            }
        }

        // așteptare absolută: până la last + T, apoi last devine last + T
        xTaskDelayUntil(&last, pdMS_TO_TICKS(periodMs));
    }
}

// TASK SPORADIC: publică alarmele, cel mult una la MIN_INTERARRIVAL_MS.
void sporadic_task(void* param) {
    bool primaAlarma = true;
    uint32_t ultimaAlarma = 0;

    for (;;) {
        AlarmEvent ev;
        xQueueReceive(alarmQueue, &ev, portMAX_DELAY);
        uint32_t acum = millis();

        if (!primaAlarma && acum - ultimaAlarma < MIN_INTERARRIVAL_MS) {
            Serial.printf("[sporadic] alarma respinsa, prea devreme (%lu ms de la precedenta)\n",
                          (unsigned long)(acum - ultimaAlarma));
            continue;
        }
        primaAlarma = false;
        ultimaAlarma = acum;

        char mesaj[96];
        snprintf(mesaj, sizeof(mesaj), "%s;%lld;%.2f;%.2f", DEVICE_ID, (long long)epoch_ms(), ev.temp, ev.prag);
        mqtt_publish("alarm", mesaj);
        Serial.printf("[sporadic] ALARMA %s\n", mesaj);
    }
}

// TASK APERIODIC: execută comenzile din coadă, în ordinea sosirii.
void aperiodic_task(void* param) {
    for (;;) {
        Command cmd;
        xQueueReceive(commandQueue, &cmd, portMAX_DELAY);

        char nume[24] = "";
        char valoare[32] = "";
        int n = sscanf(cmd.text, "%23s %31s", nume, valoare);
        char* sfarsit;
        char raspuns[96];

        if (strcmp(nume, "SET_INTERVAL") == 0) {
            long ms = strtol(valoare, &sfarsit, 10);
            if (n == 2 && *sfarsit == '\0' && ms >= 100) {
                periodMs = ms;
                snprintf(raspuns, sizeof(raspuns), "OK SET_INTERVAL %ld", ms);
            } else {
                snprintf(raspuns, sizeof(raspuns), "ERROR interval invalid (minim 100 ms): %s", cmd.text);
            }
        } else if (strcmp(nume, "SET_THRESHOLD") == 0) {
            float prag = strtof(valoare, &sfarsit);
            if (n == 2 && *sfarsit == '\0' && !isnan(prag)) {
                threshold = prag;
                snprintf(raspuns, sizeof(raspuns), "OK SET_THRESHOLD %.2f", prag);
            } else {
                snprintf(raspuns, sizeof(raspuns), "ERROR prag invalid: %s", cmd.text);
            }
        } else if (strcmp(nume, "RESET") == 0) {
            periodMs = PERIOD_MS_INITIAL;
            threshold = THRESHOLD_INITIAL;
            snprintf(raspuns, sizeof(raspuns), "OK RESET");
        } else if (strcmp(nume, "STATUS") == 0) {
            snprintf(raspuns, sizeof(raspuns), "OK STATUS interval=%lu prag=%.2f",
                     (unsigned long)periodMs, threshold);
        } else {
            snprintf(raspuns, sizeof(raspuns), "ERROR comanda necunoscuta: %s", cmd.text);
        }

        char mesaj[160];
        snprintf(mesaj, sizeof(mesaj), "%s;%lld;%s", DEVICE_ID, (long long)epoch_ms(), raspuns);
        mqtt_publish("status", mesaj);
        Serial.printf("[aperiodic] %s\n", mesaj);
    }
}

// Apelată de clientul MQTT pentru fiecare comandă primită (vezi connection.h).
// Rulează pe taskul clientului MQTT: doar copiază comanda în coadă, fără blocare.
void command_received(const char* text) {
    Serial.printf("[mqtt] comandă primită: %s\n", text);

    Command cmd;
    strncpy(cmd.text, text, COMMAND_MAX_LEN - 1);
    cmd.text[COMMAND_MAX_LEN - 1] = '\0';

    if (commandQueue == NULL || xQueueSend(commandQueue, &cmd, 0) != pdTRUE) {
        Serial.println("[mqtt] coada de comenzi plina, comanda pierduta");
    }
}

void setup() {
    Serial.begin(115200);
    // Fără așteptare la scriere: cu placa la USB, dar fără Serial Monitor deschis,
    // fiecare Serial.printf() ar aștepta până la 2 s să fie citit și ar întârzia
    // taskul care scrie. Așa, textul pe care nu-l citește nimeni se pierde.
    Serial.setTxTimeoutMs(0);
    uint32_t t = millis();
    while (!Serial && millis() - t < 3000) delay(10);  // așteptăm Serial Monitor, cel mult 3 s
    delay(200);
    Serial.println();
    Serial.printf("=== tema 02: STUDENT %s, DEVICE_ID %s ===\n", STUDENT, DEVICE_ID);

    wifi_connect();
    time_sync();

    // cozile se creează înainte de mqtt_start(): de acolo pot sosi comenzi
    alarmQueue = xQueueCreate(10, sizeof(AlarmEvent));
    commandQueue = xQueueCreate(10, sizeof(Command));
    if (alarmQueue == NULL || commandQueue == NULL) {
        Serial.println("nu s-au putut crea cozile");
        for (;;) delay(1000);
    }

    mqtt_start();

    // Priorități: periodic (T = 2 s) > sporadic (minim 5 s între sosiri) > aperiodic
    // (comenzi, fără termen strict). Toate între loopTask (1) și taskurile sistemului (20, 23).
    xTaskCreate(periodic_task, "periodic", 4096, NULL, 4, NULL);
    xTaskCreate(sporadic_task, "sporadic", 4096, NULL, 3, NULL);
    xTaskCreate(aperiodic_task, "aperiodic", 4096, NULL, 2, NULL);
}

void loop() {
    // Totul se face în taskuri: loop() nu are nimic de făcut.
    delay(1000);
}
