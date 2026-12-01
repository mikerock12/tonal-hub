package app.tonal.android;

import java.text.Normalizer;
import java.util.*;

/**
 * TH-DATA-001: Canonical genre sanitization boundary for Android.
 * Uses the shared C++20 GenreNormalizer via JNI when libtonal_muse is loaded,
 * with an identical pure-Java implementation for host JVM tests and pre-JNI calls.
 */
final class GenreFilter {
    private static final Map<String, String[]> ALIASES = new HashMap<>();
    private static final Set<String> NON_MUSICAL = new HashSet<>(Arrays.asList(
        "null", "undefined", "nan", "none", "unknown", "n/a", "na", "misc", "other", "various",
        "various artists", "desconhecido", "nao informado", "sem genero", "metadados pendentes",
        "seen live", "favorite", "favorites", "favourite", "favourites", "my favorite", "my favorites",
        "loved", "love", "liked", "awesome", "amazing", "great", "good", "cool", "best",
        "spotify", "itunes", "apple music", "youtube", "bandcamp", "discogs", "musicbrainz",
        "rateyourmusic", "under 2000 listeners", "check out", "to listen", "music", "songs",
        "my music", "american", "british", "english", "brazilian", "canadian", "german", "french",
        "japanese", "swedish", "australian", "spanish", "italian", "mexican", "irish", "scottish",
        "usa", "uk", "brazil", "brasil", "female vocalists", "male vocalists", "female fronted",
        "band", "bands", "artist", "artists", "singer", "album", "albums", "single", "ep",
        "compilation", "live", "cd", "vinyl", "mp3", "flac", "fixme", "todo", "test", "bootleg",
        "unofficial", "demo", "official", "2000s", "1990s", "1980s", "1970s", "1960s", "2010s",
        "2020s", "90s", "80s", "70s", "00s"
    ));

    static {
        add("rock", "Rock", "", "rock");
        add("alternative-rock", "Rock alternativo", "rock", "alt rock", "alt-rock", "alternative", "alternative rock", "rock alternativo");
        add("indie-rock", "Indie rock", "alternative-rock", "indie rock", "indie");
        add("punk-rock", "Punk rock", "rock", "punk", "punk rock", "skate punk");
        add("pop-punk", "Pop punk", "punk-rock", "pop punk", "pop-punk");
        add("post-punk", "Pós-punk", "punk-rock", "post punk", "post-punk", "pos-punk");
        add("hardcore", "Hardcore", "punk-rock", "hardcore", "hardcore punk");
        add("power-pop", "Power pop", "rock", "power pop", "power-pop");
        add("hard-rock", "Hard rock", "rock", "hard rock");
        add("classic-rock", "Rock clássico", "rock", "classic rock", "rock classico");
        add("progressive-rock", "Rock progressivo", "rock", "prog rock", "progressive rock", "rock progressivo");
        add("post-rock", "Post-rock", "rock", "post rock", "post-rock");
        add("grunge", "Grunge", "alternative-rock", "grunge");
        add("shoegaze", "Shoegaze", "alternative-rock", "shoegaze");
        add("garage-rock", "Garage rock", "rock", "garage rock", "garage");
        add("psychedelic-rock", "Rock psicodélico", "rock", "psychedelic rock", "psych rock", "rock psicodelico");
        add("surf-rock", "Surf rock", "rock", "surf rock");
        add("gothic-rock", "Rock gótico", "post-punk", "goth rock", "gothic rock", "goth", "rock gotico");
        add("emo", "Emo", "punk-rock", "emo");
        add("new-wave", "New wave", "rock", "new wave");
        add("darkwave", "Darkwave", "new-wave", "darkwave");
        add("industrial", "Industrial", "electronic", "industrial", "industrial rock", "industrial metal");
        add("metal", "Metal", "", "metal");
        add("heavy-metal", "Heavy metal", "metal", "heavy metal");
        add("thrash-metal", "Thrash metal", "metal", "thrash", "thrash metal");
        add("death-metal", "Death metal", "metal", "death metal");
        add("black-metal", "Black metal", "metal", "black metal");
        add("nu-metal", "Nu metal", "metal", "nu metal", "nu-metal");
        add("metalcore", "Metalcore", "metal", "metalcore");
        add("doom-metal", "Doom metal", "metal", "doom metal");
        add("power-metal", "Power metal", "metal", "power metal");
        add("pop", "Pop", "", "pop");
        add("indie-pop", "Indie pop", "pop", "indie pop");
        add("synth-pop", "Synth-pop", "pop", "synthpop", "synth pop", "synth-pop");
        add("dream-pop", "Dream pop", "indie-pop", "dream pop");
        add("electropop", "Electropop", "pop", "electropop");
        add("art-pop", "Art pop", "pop", "art pop");
        add("k-pop", "K-pop", "pop", "kpop", "k-pop");
        add("j-pop", "J-pop", "pop", "jpop", "j-pop");
        add("mpb", "MPB", "", "mpb", "musica popular brasileira");
        add("bossa-nova", "Bossa nova", "mpb", "bossa nova");
        add("samba", "Samba", "", "samba");
        add("pagode", "Pagode", "samba", "pagode");
        add("sertanejo", "Sertanejo", "", "sertanejo");
        add("forro", "Forró", "", "forro");
        add("funk-carioca", "Funk brasileiro", "", "funk brasileiro", "funk carioca");
        add("hip-hop", "Hip-hop", "", "hip hop", "hip-hop", "hiphop");
        add("rap", "Rap", "hip-hop", "rap");
        add("trap", "Trap", "hip-hop", "trap");
        add("r-and-b", "R&B", "", "r&b", "rnb", "rhythm and blues", "rhythm & blues");
        add("soul", "Soul", "", "soul", "neo soul", "neo-soul");
        add("funk", "Funk", "", "funk");
        add("disco", "Disco", "", "disco");
        add("jazz", "Jazz", "", "jazz");
        add("blues", "Blues", "", "blues");
        add("folk", "Folk", "", "folk", "folk rock");
        add("indie-folk", "Indie folk", "folk", "indie folk");
        add("country", "Country", "", "country");
        add("electronic", "Eletrônica", "", "electronic", "eletronica", "electronica", "edm", "electro");
        add("house", "House", "electronic", "house", "deep house", "tech house");
        add("techno", "Techno", "electronic", "techno");
        add("trance", "Trance", "electronic", "trance");
        add("drum-and-bass", "Drum & bass", "electronic", "drum and bass", "drum & bass", "dnb", "d&b");
        add("dubstep", "Dubstep", "electronic", "dubstep");
        add("ambient", "Ambiente", "electronic", "ambient", "ambiente");
        add("lo-fi", "Lo-fi", "electronic", "lofi", "lo fi", "lo-fi");
        add("2-step-garage", "2-step garage", "electronic", "2-step", "2 step", "2 step garage", "2-step garage", "uk garage");
        add("8-bit", "8-bit", "electronic", "8 bit", "8-bit", "chiptune");
        add("classical", "Clássica", "", "classical", "classic", "classica", "musica classica");
        add("reggae", "Reggae", "", "reggae");
        add("ska", "Ska", "", "ska", "ska punk");
        add("2-tone", "2 Tone", "ska", "2 tone", "2-tone", "two tone", "two-tone");
        add("latin", "Latina", "", "latin", "latina", "musica latina");
        add("reggaeton", "Reggaeton", "latin", "reggaeton");
        add("gospel", "Gospel", "", "gospel");
        add("soundtrack", "Trilha sonora", "", "soundtrack", "ost", "score", "film score", "trilha sonora");
    }

    private static void add(String id, String label, String parent, String... keys) {
        String[] entry = {id, label, parent};
        ALIASES.put(fold(id), entry);
        ALIASES.put(fold(label), entry);
        for (String k : keys) ALIASES.put(fold(k), entry);
    }

    static String fold(String raw) {
        if (raw == null) return "";
        String n = Normalizer.normalize(raw, Normalizer.Form.NFKC);
        n = Normalizer.normalize(n, Normalizer.Form.NFD).replaceAll("\\p{M}+", "");
        n = n.replace('\u2010', '-').replace('\u2011', '-').replace('\u2012', '-')
             .replace('\u2013', '-').replace('\u2014', '-').replace('\u2212', '-');
        return n.toLowerCase(Locale.ROOT).replaceAll("\\s+", " ").trim();
    }

    static final class Item {
        final String id, label, parentId;
        final boolean recognized;
        Item(String id, String label, String parentId, boolean recognized) {
            this.id = id; this.label = label; this.parentId = parentId; this.recognized = recognized;
        }
    }

    static Item parseOne(String raw) {
        if (raw == null || raw.isEmpty()) return null;
        for (int i = 0; i < raw.length(); i++) {
            char c = raw.charAt(i);
            if (c < 0x20 || c == 0x7F || "{}[]<>\"\\".indexOf(c) >= 0) return null;
        }
        String folded = fold(raw);
        if (folded.isEmpty() || folded.length() > 48) return null;
        if (folded.contains("http://") || folded.contains("https://") || folded.contains("www.")
                || folded.contains("://") || folded.contains(".com") || folded.contains(".org") || folded.contains(".net"))
            return null;
        if (folded.matches("[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}")) return null;
        if (folded.length() >= 8 && !folded.contains(" ") && folded.matches("[0-9a-f]+") && folded.matches(".*\\d.*"))
            return null;
        if (folded.matches(".*\\d{5,}.*")) return null;
        boolean hasLetter = false;
        for (int i = 0; i < folded.length(); i++) if (Character.isLetter(folded.charAt(i))) { hasLetter = true; break; }
        if (!hasLetter) return null;
        if (NON_MUSICAL.contains(folded)) return null;

        String[] hit = ALIASES.get(folded);
        if (hit == null) hit = ALIASES.get(folded.replace('-', ' '));
        if (hit != null) return new Item(hit[0], hit[1], hit[2], true);

        if (folded.length() < 2) return null;
        String slug = folded.replace("&", "-and-").replaceAll("[^a-z0-9]+", "-").replaceAll("^-+|-+$", "");
        if (slug.isEmpty()) return null;
        String clean = raw.trim().replaceAll("\\s+", " ");
        if (!clean.isEmpty() && Character.isLowerCase(clean.charAt(0)))
            clean = Character.toUpperCase(clean.charAt(0)) + clean.substring(1);
        return new Item(slug, clean, "", false);
    }

    static List<Item> parseList(String raw, int max) {
        ArrayList<Item> out = new ArrayList<>();
        if (raw == null || raw.trim().isEmpty()) return out;
        LinkedHashSet<String> seen = new LinkedHashSet<>();
        for (String part : raw.split("[,;|•\\r\\n]+")) {
            Item item = parseOne(part);
            if (item != null && seen.add(item.id) && out.size() < max) out.add(item);
        }
        return out;
    }

    static String normalize(String raw) {
        if (raw == null || raw.trim().isEmpty()) return "";
        if (LivingNative.READY) {
            try { return LivingNative.normalizeGenreString(raw, "", ""); } catch (Throwable ignored) {}
        }
        List<Item> items = parseList(raw, 6);
        StringJoiner j = new StringJoiner(", ");
        for (Item i : items) j.add(i.label);
        return j.toString();
    }

    /** Extracts clean genres from MusicBrainz: genres[] first, tags[] only when recognized musical genres. */
    static String fromMusicBrainz(List<Map.Entry<String, Integer>> mbGenres,
                                  List<Map.Entry<String, Integer>> mbTags, int max) {
        if (LivingNative.READY) {
            try {
                String[] gn = new String[mbGenres.size()]; int[] gc = new int[mbGenres.size()];
                for (int i = 0; i < mbGenres.size(); i++) { gn[i] = mbGenres.get(i).getKey(); gc[i] = mbGenres.get(i).getValue(); }
                String[] tn = new String[mbTags.size()]; int[] tc = new int[mbTags.size()];
                for (int i = 0; i < mbTags.size(); i++) { tn[i] = mbTags.get(i).getKey(); tc[i] = mbTags.get(i).getValue(); }
                return LivingNative.extractMusicBrainzGenres(gn, gc, tn, tc);
            } catch (Throwable ignored) {}
        }
        ArrayList<Map.Entry<String, Integer>> gSorted = new ArrayList<>(mbGenres);
        gSorted.sort((a, b) -> Integer.compare(b.getValue(), a.getValue()));
        ArrayList<Map.Entry<String, Integer>> tSorted = new ArrayList<>(mbTags);
        tSorted.sort((a, b) -> Integer.compare(b.getValue(), a.getValue()));
        LinkedHashSet<String> seen = new LinkedHashSet<>();
        StringJoiner out = new StringJoiner(", ");
        int count = 0;
        for (Map.Entry<String, Integer> e : gSorted) {
            if (e.getValue() <= 0 || count >= max) continue;
            Item item = parseOne(e.getKey());
            if (item != null && seen.add(item.id)) { out.add(item.label); count++; }
        }
        for (Map.Entry<String, Integer> e : tSorted) {
            if (e.getValue() <= 0 || count >= max) continue;
            Item item = parseOne(e.getKey());
            if (item != null && item.recognized && seen.add(item.id)) { out.add(item.label); count++; }
        }
        return out.toString();
    }

    private GenreFilter() {}
}
