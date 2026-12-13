package ssatr.service;

import java.util.HashMap;

/**
 * Ultima stare cunoscută a fiecărui device: ultima temperatură, momentul
 * ultimului mesaj, numărul de alarme etc.
 *
 * Este actualizată de thread-urile MessageProcessor și citită de CommandConsole,
 * deci accesul trebuie sincronizat.
 */
public class Dashboard {

    private final HashMap<String, Double> temperaturi = new HashMap<>();
    private final HashMap<String, Long> ultimulMesaj = new HashMap<>();
    private final HashMap<String, Integer> alarme = new HashMap<>();

    public synchronized void updateTemperature(String deviceId, double temp) {
        temperaturi.put(deviceId, temp);
        ultimulMesaj.put(deviceId, System.currentTimeMillis());
    }

    public synchronized void addAlarm(String deviceId) {
        alarme.put(deviceId, alarme.getOrDefault(deviceId, 0) + 1);
    }

    /** Afișează un tabel cu starea tuturor device-urilor. */
    public synchronized void print() {
        System.out.println("DEVICE       TEMP     ULTIMUL MESAJ   ALARME");
        long acum = System.currentTimeMillis();

        for (String id : temperaturi.keySet()) {
            long secunde = (acum - ultimulMesaj.get(id)) / 1000;
            System.out.printf("%-12s %-8.2f acum %-10s %d%n", id, temperaturi.get(id), secunde + " s", alarme.getOrDefault(id, 0));
        }
    }
}
