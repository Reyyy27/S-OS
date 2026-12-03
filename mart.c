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

<<<<<<< Updated upstream
=======
static int mart_job_entry(void* context) {
    MartJob* job = (MartJob*)context;
    job->result = MART_RESULT_FAILED;
    mutex_lock(&inventory_mutex);

    if (job->operation == MART_JOB_LIST) {
        static const int KW[4] = { 3, 22, 10, 5 };
        kprint("=== KATALOG INVENTARIS SOS ===\n");
        tbl_border(KW, 4);
        tbl_cell("ID", KW[0], true); tbl_cell("NAMA BARANG", KW[1], false);
        tbl_cell("HARGA (Rp)", KW[2], true); tbl_cell("STOK", KW[3], true); tbl_end();
        tbl_border(KW, 4);
        if (!head_barang) {
            tbl_cell("(Katalog kosong)", 22 + 3 + 10 + 5 + 9, false);
            tbl_end();
        } else {
            for (Barang* item = head_barang; item; item = item->next) {
                tbl_cell_int(item->id, KW[0]);
                tbl_cell(item->nama, KW[1], false);
                tbl_cell_int(item->harga, KW[2]);
                tbl_cell_int(item->stok, KW[3]);
                tbl_end();
            }
        }
        tbl_border(KW, 4);
        job->result = MART_RESULT_OK;
    } else if (job->operation == MART_JOB_SEARCH) {
        static const int KW[4] = { 3, 22, 10, 5 };
        kprint("Hasil pencarian untuk '"); kprint(job->text); kprint("':\n");
        tbl_border(KW, 4);
        tbl_cell("ID", KW[0], true); tbl_cell("NAMA BARANG", KW[1], false);
        tbl_cell("HARGA (Rp)", KW[2], true); tbl_cell("STOK", KW[3], true); tbl_end();
        tbl_border(KW, 4);
        int found = 0;
        for (Barang* item = head_barang; item; item = item->next) {
            if (str_contains_icase(item->nama, job->text)) {
                tbl_cell_int(item->id, KW[0]);
                tbl_cell(item->nama, KW[1], false);
                tbl_cell_int(item->harga, KW[2]);
                tbl_cell_int(item->stok, KW[3]);
                tbl_end();
                found++;
            }
        }
        if (found == 0) {
            tbl_cell("(tidak ada yang cocok)", 22 + 3 + 10 + 5 + 9, false);
            tbl_end();
        }
        tbl_border(KW, 4);
        job->result_value = found;
        job->result = MART_RESULT_OK;
    } else if (job->operation == MART_JOB_CREATE) {
        if (add_barang_unlocked(job->text, job->price, job->stock)) {
            job->result = MART_RESULT_OK;
        } else {
            job->result = MART_RESULT_OUT_OF_MEMORY;
        }
    } else if (job->operation == MART_JOB_UPDATE) {
        Barang* item = find_barang_unlocked(job->id);
        if (!item) {
            job->result = MART_RESULT_NOT_FOUND;
        } else {
            copy_item_name(item->nama, job->text);
            item->harga = job->price;
            item->stok = job->stock;
            job->result = MART_RESULT_OK;
        }
    } else if (job->operation == MART_JOB_DELETE) {
        Barang* previous = NULL;
        Barang* item = head_barang;
        while (item && item->id != job->id) {
            previous = item;
            item = item->next;
        }
        if (!item) {
            job->result = MART_RESULT_NOT_FOUND;
        } else {
            if (previous) previous->next = item->next;
            else head_barang = item->next;
            kfree(item);
            job->result = MART_RESULT_OK;
        }
    } else if (job->operation == MART_JOB_BUY) {
        Barang* item = find_barang_unlocked(job->id);
        if (!item) {
            job->result = MART_RESULT_NOT_FOUND;
        } else if (item->stok < job->quantity) {
            job->result = MART_RESULT_OUT_OF_STOCK;
        } else if (item->harga > 0 && job->quantity > 2147483647 / item->harga) {
            job->result = MART_RESULT_TOTAL_OVERFLOW;
        } else {
            item->stok -= job->quantity;
            job->price = item->harga;
            job->result_value = item->harga * job->quantity;
            copy_item_name(job->text, item->nama);
            if (vfs_update("struk.txt", item->nama))
                kprint("[VFS] struk.txt diperbarui.\n");
            else
                kprint("[VFS] Gagal memperbarui struk.txt.\n");
            job->result = MART_RESULT_OK;
        }
    }

    mutex_unlock(&inventory_mutex);
    return job->result == MART_RESULT_OK;
}

static bool run_mart_job(MartJob* job, const char* job_type) {
    int tid = thread_create_with_context(job_type, job_type, mart_job_entry, job, sizeof(*job));
    if (tid < 0) {
        kprint("[THREAD ERROR] Slot thread penuh atau konteks pekerjaan tidak valid; operasi tidak dijalankan.\n");
        return false;
    }
    MartJob completed;
    if (!thread_join(tid, &completed, sizeof(completed))) {
        kprint("[THREAD ERROR] Gagal menunggu hasil TID "); kprint_int(tid); kprint(".\n");
        return false;
    }
    *job = completed;
    return job->result == MART_RESULT_OK;
}

>>>>>>> Stashed changes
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
<<<<<<< Updated upstream
    kprint("[KASIR] ID Barang tidak ditemukan.\n");
=======
    kprint("[STRUK] Terjual: "); kprint(job.text);
    kprint(" x"); kprint_int(quantity);
    kprint(" = Rp "); kprint_int(job.result_value); kprint("\n");
>>>>>>> Stashed changes
}