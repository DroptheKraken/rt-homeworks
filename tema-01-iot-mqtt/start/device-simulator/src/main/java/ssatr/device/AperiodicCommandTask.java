package ssatr.device;

import java.util.concurrent.BlockingQueue;

/**
 * TASK APERIODIC: execută comenzile primite de la business service.
 *
 * Comenzile sosesc oricând, pe MQTT, fără un interval minim între ele, și sunt
 * puse în coada commands. Fiecare comandă eliberează un job al taskului.
 * Comenzi care trebuie suportate:
 *
 *   SET_INTERVAL <ms>       schimbă perioada T a taskului periodic
 *   SET_THRESHOLD <valoare> schimbă pragul de alarmă
 *   RESET                   readuce senzorul la valoarea inițială
 *   STATUS                  raportează perioada și pragul curente
 *
 * După executarea fiecărei comenzi, device-ul publică pe Config.statusTopic(deviceId)
 * o confirmare: "deviceId;timestamp;text", de exemplu
 * "device-1;1727600000000;OK SET_INTERVAL 1000".
 */
public class AperiodicCommandTask implements Runnable {

    private final String deviceId;
    private final TemperatureSensor sensor;
    private final MqttConnection mqtt;
    private final BlockingQueue<String> commands;
    private final PeriodicTelemetryTask periodic;

    public AperiodicCommandTask(String deviceId, TemperatureSensor sensor, MqttConnection mqtt,
                                BlockingQueue<String> commands, PeriodicTelemetryTask periodic) {
        this.deviceId = deviceId;
        this.sensor = sensor;
        this.mqtt = mqtt;
        this.commands = commands;
        this.periodic = periodic;
    }

    @Override
    public void run() {
        try {
            while (true) {
                String command = commands.take();
                String[] parti = command.split(" ");
                String raspuns;

                try {
                    if (parti[0].equals("SET_INTERVAL")) {
                        long ms = Long.parseLong(parti[1]);
                        if (ms > 0) {
                            periodic.setPeriodMs(ms);
                            raspuns = "OK SET_INTERVAL " + ms;
                        } else {
                            raspuns = "ERROR intervalul trebuie sa fie pozitiv";
                        }
                    } else if (parti[0].equals("SET_THRESHOLD")) {
                        double prag = Double.parseDouble(parti[1]);
                        periodic.setThreshold(prag);
                        raspuns = "OK SET_THRESHOLD " + prag;
                    } else if (parti[0].equals("RESET")) {
                        sensor.reset();
                        raspuns = "OK RESET";
                    } else if (parti[0].equals("STATUS")) {
                        raspuns = "OK STATUS interval=" + periodic.getPeriodMs() + " prag=" + periodic.getThreshold();
                    } else {
                        raspuns = "ERROR comanda necunoscuta: " + command;
                    }
                } catch (Exception e) {
                    raspuns = "ERROR comanda invalida: " + command;
                }

                String mesaj = deviceId + ";" + System.currentTimeMillis() + ";" + raspuns;
                mqtt.publish(Config.statusTopic(deviceId), mesaj);
                System.out.println("[aperiodic] " + mesaj);
            }
        } catch (InterruptedException e) {
            System.out.println("[aperiodic] oprit");
        }
    }
}
