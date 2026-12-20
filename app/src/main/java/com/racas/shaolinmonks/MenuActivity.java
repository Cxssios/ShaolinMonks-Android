package com.racas.shaolinmonks;
import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.text.InputType;
import android.view.Gravity;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.util.*;

public class MenuActivity extends Activity {
    EditText ip;
    TextView status;

    String myIp() {
        try {
            for (NetworkInterface n : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                String name = n.getName();
                if (!name.startsWith("wlan") && !name.startsWith("ap")) continue;
                for (InetAddress a : Collections.list(n.getInetAddresses()))
                    if (a instanceof Inet4Address) return a.getHostAddress();
            }
        } catch (Exception e) {}
        return "sin WiFi";
    }

    boolean write(String line) {
        try {
            File f = new File("/storage/emulated/0/ShaolinMonks/netplay.txt");
            if (line == null) { f.delete(); return true; }
            FileWriter w = new FileWriter(f);
            w.write(line + "\n"); w.close();
            return true;
        } catch (Exception e) { return false; }
    }

    void play(String line) {
        if (!Environment.isExternalStorageManager()) {
            Toast.makeText(this, "Activa acceso a todos los archivos", Toast.LENGTH_LONG).show();
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                Uri.parse("package:" + getPackageName())));
            return;
        }
        if (!write(line)) {
            status.setText("No pude escribir en la carpeta ShaolinMonks");
            return;
        }
        startActivity(new Intent(this, ShaolinMonksActivity.class));
        finish();
    }

    Button btn(String t) {
        Button b = new Button(this);
        b.setText(t); b.setTextSize(18);
        return b;
    }

    protected void onCreate(Bundle s) {
        super.onCreate(s);
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setGravity(Gravity.CENTER);
        l.setPadding(60, 60, 60, 60);
        l.setBackgroundColor(Color.BLACK);

        TextView title = new TextView(this);
        title.setText("SHAOLIN MONKS");
        title.setTextColor(Color.WHITE);
        title.setTextSize(28);
        title.setGravity(Gravity.CENTER);
        l.addView(title);

        status = new TextView(this);
        status.setText("Tu IP: " + myIp());
        status.setTextColor(Color.LTGRAY);
        status.setGravity(Gravity.CENTER);
        status.setPadding(0, 30, 0, 30);
        l.addView(status);

        Button host = btn("Crear partida (jugador 1)");
        host.setOnClickListener(v -> play("mode=host\nport=7777"));
        l.addView(host);

        ip = new EditText(this);
        ip.setHint("IP del amigo, ej: 192.168.1.50");
        ip.setInputType(InputType.TYPE_CLASS_PHONE);
        ip.setTextColor(Color.WHITE);
        ip.setHintTextColor(Color.GRAY);
        l.addView(ip);

        Button guest = btn("Unirse (jugador 2)");
        guest.setOnClickListener(v -> {
            String t = ip.getText().toString().trim();
            if (t.isEmpty()) { status.setText("Escribe la IP primero"); return; }
            play("mode=guest\nip=" + t + "\nport=7777");
        });
        l.addView(guest);

        Button solo = btn("Jugar solo");
        solo.setOnClickListener(v -> play(null));
        l.addView(solo);

        setContentView(l);
    }
}
