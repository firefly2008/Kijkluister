package com.hometv.launcher;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.zip.GZIPInputStream;

/**
 * Kijkluister: ophalen over http(s) met een grens aan tijd en omvang. Volgt ook een doorverwijzing van http naar https
 * en terug (veel aanbieders doen dat). Foutmeldingen noemen nooit het adres: daar kan een wachtwoord in staan.
 */
final class KlHttp {
    private KlHttp() {}

    static final String AGENT = "Kijkluister-Andro/1.0";
    private static final int CONNECT_MS = 10_000, READ_MS = 25_000, MAX_REDIRECTS = 6;

    static HttpURLConnection open(String address) throws IOException {
        URL url = new URL(address);
        for (int i = 0; i < MAX_REDIRECTS; i++) {
            String scheme = url.getProtocol();
            if (!"http".equals(scheme) && !"https".equals(scheme)) throw new IOException("geen http-adres");
            HttpURLConnection c = (HttpURLConnection) url.openConnection();
            c.setConnectTimeout(CONNECT_MS);
            c.setReadTimeout(READ_MS);
            c.setInstanceFollowRedirects(false);
            c.setRequestProperty("User-Agent", AGENT);
            int status = c.getResponseCode();
            if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                String to = c.getHeaderField("Location");
                c.disconnect();
                if (to == null) throw new IOException("http " + status);
                url = new URL(url, to);
                continue;
            }
            if (status != 200) {
                c.disconnect();
                throw new IOException("http " + status);
            }
            return c;
        }
        throw new IOException("te veel doorverwijzingen");
    }

    static byte[] bytes(String address, int max) throws IOException {
        HttpURLConnection c = open(address);
        try (InputStream in = c.getInputStream()) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            copy(in, out, max);
            return out.toByteArray();
        } finally {
            c.disconnect();
        }
    }

    static String text(String address, int max) throws IOException {
        return new String(bytes(address, max), "UTF-8");
    }

    /** Naar een bestand; het oude blijft staan tot het nieuwe helemaal binnen is. */
    static void file(String address, File to, long max) throws IOException {
        File part = new File(to.getPath() + ".part");
        HttpURLConnection c = open(address);
        try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(part)) {
            copy(in, out, max);
        } catch (IOException e) {
            part.delete();
            throw e;
        } finally {
            c.disconnect();
        }
        if (!part.renameTo(to)) {
            part.delete();
            throw new IOException("opslaan mislukt");
        }
    }

    /** Pakt gzip uit als het dat is. */
    static InputStream unzip(InputStream in) throws IOException {
        java.io.BufferedInputStream b = new java.io.BufferedInputStream(in, 64 * 1024);
        b.mark(2);
        int x = b.read(), y = b.read();
        b.reset();
        return x == 0x1f && y == 0x8b ? new GZIPInputStream(b, 64 * 1024) : b;
    }

    private static void copy(InputStream in, OutputStream out, long max) throws IOException {
        byte[] buf = new byte[32 * 1024];
        long total = 0;
        int n;
        while ((n = in.read(buf)) > 0) {
            total += n;
            if (total > max) throw new IOException("te groot");
            out.write(buf, 0, n);
        }
    }
}
