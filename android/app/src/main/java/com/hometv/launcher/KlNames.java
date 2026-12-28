package com.hometv.launcher;

/** Kijkluister: zendernamen zonder "(1080p)" en "[Not 24/7]" erachter, en de letters voor een zender zonder logo. */
final class KlNames {
    private KlNames() {}

    static String clean(String name) {
        String s = name.replaceAll("\\s*\\((?:\\d{3,4}[pi]|[Uu]?[HhSs][Dd])\\)", "").replaceAll("\\s*\\[[^\\]]*\\]", "").trim();
        return s.isEmpty() ? name : s;
    }

    static String initials(String name) {
        StringBuilder b = new StringBuilder();
        for (String w : name.split("[^\\p{L}\\p{N}]+")) {
            if (w.isEmpty()) continue;
            b.append(Character.toUpperCase(w.charAt(0)));
            if (b.length() == 2) break;
        }
        return b.toString();
    }
}
