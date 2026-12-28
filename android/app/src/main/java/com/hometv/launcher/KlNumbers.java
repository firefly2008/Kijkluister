package com.hometv.launcher;

import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/** Kijkluister: kanaalnummers. Een nummer van de aanbieder blijft; de rest krijgt op volgorde het eerste vrije nummer. */
final class KlNumbers {
    private KlNumbers() {}

    static Map<String, Integer> of(List<KlChannel> channels) {
        Map<String, Integer> out = new HashMap<>();
        Set<Integer> used = new HashSet<>();
        for (KlChannel c : channels) if (c.number > 0 && used.add(c.number)) out.put(c.id(), c.number);
        int next = 1;
        for (KlChannel c : channels) {
            if (out.containsKey(c.id())) continue;
            while (!used.add(next)) next++;
            out.put(c.id(), next);
        }
        return out;
    }
}
