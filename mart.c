#include "mart.h"

static UserRole current_role = ROLE_KASIR;
static Barang* head_barang = NULL;
static int next_id = 1;

void mart_init(void) {
    // Data awal minimarket (dialokasikan menggunakan kmalloc)
    current_role = ROLE_MANAGER;
    cmd_tambah_barang("Indomie_Goreng", 3500, 50);
    cmd_tambah_barang("Aqua_600ml", 4000, 40);
    cmd_tambah_barang("Kopi_Kapal_Api", 2000, 100);
    cmd_tambah_barang("Beras_Sania_5kg", 72000, 15);
    cmd_tambah_barang("Roti_Tawar_Sari", 15000, 20);
    // Kembalikan default role ke Kasir untuk keamanan
    current_role = ROLE_KASIR;
}

void cmd_login(const char* role_str) {
    if (strcmp(role_str, "manager") == 0) {
        current_role = ROLE_MANAGER;
        term_set_color(10, 0);
        kprint("[AUTH] Login berhasil sebagai MANAGER (Akses Penuh).\n");
    } else if (strcmp(role_str, "kasir") == 0) {
        current_role = ROLE_KASIR;
        term_set_color(11, 0);
        kprint("[AUTH] Login berhasil sebagai KASIR (Akses Terbatas).\n");
    } else {
        term_set_color(12, 0);
        kprint("[AUTH] Role tidak dikenal! Gunakan: login kasir | login manager\n");
    }
    term_set_color(15, 0);
}

void cmd_list_barang(void) {
    kprint("=== KATALOG INVENTARIS SOS ===\n");
    kprint("ID  | NAMA BARANG          | HARGA (Rp) | STOK\n");
    kprint("----+----------------------+------------+------\n");
    Barang* curr = head_barang;
    if (!curr) {
        kprint(" (Katalog kosong)\n");
        return;
    }
    while (curr != NULL) {
        kprint(" "); kprint_int(curr->id); kprint("  | ");
        kprint(curr->nama);
        int pad = 20 - (int)strlen(curr->nama);
        while (pad-- > 0) kprint(" ");
        kprint(" | ");
        kprint_int(curr->harga);
        kprint("       | ");
        kprint_int(curr->stok);
        kprint("\n");
        curr = curr->next;
    }
}

void cmd_cari_barang(const char* keyword) {
    kprint("Hasil pencarian untuk '"); kprint(keyword); kprint("':\n");
    Barang* curr = head_barang;
    int found = 0;
    while (curr != NULL) {
        if (str_contains_icase(curr->nama, keyword)) {
            kprint(" [ID "); kprint_int(curr->id); kprint("] ");
            kprint(curr->nama);
            kprint(" - Rp "); kprint_int(curr->harga);
            kprint(" (Stok: "); kprint_int(curr->stok); kprint(")\n");
            found++;
        }
        curr = curr->next;
    }
    if (found == 0) {
        kprint(" -> Barang tidak ditemukan.\n");
    } else {
        thread_trace_crud_op("MART", "READ", keyword, 2);
    }
}

bool cmd_tambah_barang(const char* nama, int harga, int stok) {
    // Syarat 8: Proteksi Hak Akses
    if (current_role != ROLE_MANAGER) {
        term_set_color(12, 0);
        kprint("[ACCESS DENIED] Hanya MANAGER yang boleh menambah barang! (Ketik 'login manager')\n");
        term_set_color(15, 0);
        return false;
    }
    if (!nama || !nama[0] || strlen(nama) >= sizeof(((Barang*)0)->nama) || harga < 0 || stok < 0) {
        kprint("[ERROR] Nama, harga, atau stok tidak valid.\n");
        return false;
    }

    // Syarat 6: Alokasi Memori Dinamis dengan kmalloc
    Barang* baru = (Barang*)kmalloc(sizeof(Barang));
    if (baru == NULL) {
        term_set_color(12, 0);
        kprint("[ERROR] Out of Memory! Gagal menambah barang baru.\n");
        term_set_color(15, 0);
        return false;
    }

    baru->id = next_id++;
    for (size_t i = 0; nama[i]; i++) baru->nama[i] = ascii_to_lower(nama[i]);
    baru->nama[strlen(nama)] = '\0';
    baru->harga = harga;
    baru->stok = stok;
    baru->next = NULL;

    if (head_barang == NULL) {
        head_barang = baru;
    } else {
        Barang* curr = head_barang;
        while (curr->next != NULL) curr = curr->next;
        curr->next = baru;
    }
    thread_trace_crud_op("MART", "CREATE", baru->nama, 4);
    return true;
}

bool cmd_ubah_barang(int id, const char* nama, int harga, int stok) {
    if (current_role != ROLE_MANAGER) {
        kprint("[ACCESS DENIED] Hanya MANAGER yang boleh mengubah barang.\n");
        return false;
    }
    if (!nama || !nama[0] || strlen(nama) >= sizeof(((Barang*)0)->nama) || harga < 0 || stok < 0) {
        kprint("[ERROR] Nama, harga, atau stok tidak valid.\n");
        return false;
    }
    Barang* curr = head_barang;
    while (curr && curr->id != id) curr = curr->next;
    if (!curr) {
        kprint("[INFO] Barang dengan ID tersebut tidak ditemukan.\n");
        return false;
    }
    for (size_t i = 0; nama[i]; i++) curr->nama[i] = ascii_to_lower(nama[i]);
    curr->nama[strlen(nama)] = '\0';
    curr->harga = harga;
    curr->stok = stok;
    kprint("[SUKSES] Data barang ID "); kprint_int(id); kprint(" berhasil diperbarui.\n");
    thread_trace_crud_op("MART", "UPDATE", curr->nama, 3);
    return true;
}

bool cmd_hapus_barang(int id) {
    // Syarat 8: Proteksi Hak Akses
    if (current_role != ROLE_MANAGER) {
        term_set_color(12, 0);
        kprint("[ACCESS DENIED] Hanya MANAGER yang boleh menghapus barang!\n");
        term_set_color(15, 0);
        return false;
    }

    Barang* curr = head_barang;
    Barang* prev = NULL;
    while (curr != NULL) {
        if (curr->id == id) {
            char deleted_name[32];
            strcpy(deleted_name, curr->nama);

            if (prev == NULL) head_barang = curr->next;
            else prev->next = curr->next;

            // Syarat 6: Pelepasan memori dengan kfree
            kfree(curr);
            term_set_color(10, 0);
            kprint("[SUKSES] Barang ID "); kprint_int(id); kprint(" dihapus & memori dibebaskan (kfree).\n");
            term_set_color(15, 0);
            thread_trace_crud_op("MART", "DELETE", deleted_name, 3);
            return true;
        }
        prev = curr;
        curr = curr->next;
    }
    kprint("[INFO] Barang dengan ID tersebut tidak ditemukan.\n");
    return false;
}

void cmd_beli_barang(int id, int qty) {
    if (id <= 0 || qty <= 0) {
        kprint("[KASIR] ID dan jumlah harus lebih besar dari nol.\n");
        return;
    }
    Barang* curr = head_barang;
    while (curr != NULL) {
        if (curr->id == id) {
            if (curr->stok < qty) {
                kprint("[KASIR] Stok tidak mencukupi!\n");
                return;
            }
            int stok_awal = curr->stok;
            curr->stok -= qty;
            int total = curr->harga * qty;
            kprint("[STRUK] Terjual: "); kprint(curr->nama);
            kprint(" x"); kprint_int(qty);
            kprint(" = Rp "); kprint_int(total); kprint("\n");
            kprint("[STOK] "); kprint_int(stok_awal); kprint(" -> "); kprint_int(curr->stok); kprint("\n");

            // Syarat 7: Update file struk.txt di VFS RAMDisk otomatis
            if (vfs_update("struk.txt", curr->nama))
                kprint("[VFS] struk.txt diperbarui. Gunakan 'vfs_read struk.txt' untuk melihatnya.\n");
            else
                kprint("[VFS] Gagal memperbarui struk.txt. Buat kembali dengan vfs_create.\n");
            thread_trace_crud_op("MART", "BUY_UPD", curr->nama, 4);
            return;
        }
        curr = curr->next;
    }
    kprint("[KASIR] ID Barang tidak ditemukan.\n");
}