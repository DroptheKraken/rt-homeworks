package ssatr.service;

import java.util.concurrent.BlockingQueue;

/**
 * Preia mesajele de un anumit tip ("telemetry", "alarm" sau "status") din coada
 * inbox, le salvează și actualizează dashboard-ul.
 *
 * Formatul mesajelor (câmpuri separate prin ";"):
 *   telemetry:  deviceId;timestamp;temperatura
 *   alarm:      deviceId;timestamp;temperatura;prag
 *   status:     deviceId;timestamp;text
 */
public class MessageProcessor implements Runnable {

    private final String kind;
    private final BlockingQueue<String> inbox;
    private final CsvStorage storage;
    private final Dashboard dashboard;

    public MessageProcessor(String kind, BlockingQueue<String> inbox, CsvStorage storage, Dashboard dashboard) {
        this.kind = kind;
        this.inbox = inbox;
        this.storage = storage;
        this.dashboard = dashboard;
    }

    @Override
    public void run() {
        try {
            while (true) {
                String mesaj = inbox.take();
                storage.append(kind, mesaj);

                try {
                    String[] campuri = mesaj.split(";");
                    String deviceId = campuri[0];

                    if (kind.equals("telemetry")) {
                        dashboard.updateTemperature(deviceId, Double.parseDouble(campuri[2]));
                    } else if (kind.equals("alarm")) {
                        dashboard.addAlarm(deviceId);
                        System.out.println("!!! ALARMA: " + mesaj);
                    } else {
                        System.out.println(">>> " + mesaj);
                    }
                } catch (Exception e) {
                    System.out.println("Mesaj invalid: " + mesaj);
                }
            }
        } catch (InterruptedException e) {
            System.out.println("Procesare " + kind + " oprita");
        }
    }
}
