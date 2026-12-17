/* SPDX-License-Identifier: MIT */

/*
 * To change this license header, choose License Headers in Project Properties.
 * To change this template file, choose Tools | Templates
 * and open the template in the editor.
 */
package org.mini.gui;

import org.mini.json.JsonParser;

import java.util.HashMap;
import java.util.Map;

/**
 * 使用豆包进行翻译，提示语如下：
 * 按这些语言代码翻译短语 “UPDATE”  ,翻译顺序为    "en_US", "zh_CN",  "zh_TW",  "ko_KR",  "fr_FR",  "es_ES",  "it_IT",  "ja_JP",  "de_DE", "ru_RU"，输出的格式为用半角双引号把翻译出的文字括起来，并用半角逗号分隔，不要加入其他解释在答案里
 *
 * @author Gust
 */
public class GLanguage {

    static public final int ID_NO_DEF = -1;
    static public final int ID_ENG = 0;
    static public final int ID_CHN = 1;
    static public final int ID_CHT = 2;
    static public final int ID_KOR = 3;
    static public final int ID_FRA = 4;
    static public final int ID_ESP = 5;
    static public final int ID_ITA = 6;
    static public final int ID_JPA = 7;
    static public final int ID_GER = 8;
    static public final int ID_RUS = 9;

    static public final String[] LANG_NAMES = {
            "English",//english
            "简体中文",//simple chinese
            "繁體中文",//traditional chinese
            "한국어",//korean
            "Français",//frances
            "Español",//spanish
            "Italiano",//italiano
            "日本語",//japanese
            "Deutsch",//german
            "Русский"//russian
    };
    static public final String[] LANG_CODES = {
            "en_US",
            "zh_CN",
            "zh_TW",
            "ko_KR",
            "fr_FR",
            "es_ES",
            "it_IT",
            "ja_JP",
            "de_DE",
            "ru_RU"
    };
    static public final String[] LANG_CODES_SHORT = {
            "en",
            "zh",
            "zh",
            "ko",
            "fr",
            "es",
            "it",
            "ja",
            "de",
            "ru"
    };
    static Map<String, String[]> lang = new HashMap();
    static Map<String, Map<String, String[]>> app2ext = new HashMap();

    static int cur_lang = ID_ENG;

    /**
     * api range language strings
     */
    static {
        initGuiSrings();
    }

    static private void initGuiSrings() {
        addStringInner("SeleAll", new String[]{"SeleAll", "全选", "全選", "모두선택", "Tout sélectionner", "Seleccionar todo", "Seleziona tutto", "すべて選択", "Alles auswählen", "Выбрать все"});
        addStringInner("Copy", new String[]{"Copy", "复制", "復制", "복사", "Copier", "Copiar", "Copiare", "コピー", "Kopieren", "Копировать"});
        addStringInner("Select", new String[]{"Select", "选择", "選擇", "선택", "Sélectionner", "Seleccionar", "Selezionare", "選択", "Auswählen", "Выбрать"});
        addStringInner("Paste", new String[]{"Paste", "粘贴", "貼上", "붙여넣기", "Coller", "Pegar", "Incollare", "貼り付ける", "Einfügen", "Вставить"});
        addStringInner("Cut", new String[]{"Cut", "剪切", "剪下", "자르기", "Couper", "Cortar", "Tagliare", "切り取る", "Schneiden", "Вырезать"});
        addStringInner("Files ready to move", new String[]{"Ready to move. Choose a destination and paste.", "已剪切，请选择目标文件夹后粘贴。", "已剪下，請選擇目標資料夾後貼上。", "이동할 준비가 되었습니다. 대상 폴더를 선택하고 붙여넣으세요.", "Prêt à déplacer. Choisissez un dossier et collez.", "Listo para mover. Seleccione una carpeta y pegue.", "Pronto per lo spostamento. Scegli una cartella e incolla.", "移動する準備ができました。移動先を選んで貼り付けてください。", "Zum Verschieben bereit. Zielordner wählen und einfügen.", "Готово к перемещению. Выберите папку и вставьте."});
        addStringInner("Files copied", new String[]{"Copied. Choose a destination and paste.", "已复制，请选择目标文件夹后粘贴。", "已複製，請選擇目標資料夾後貼上。", "복사되었습니다. 대상 폴더를 선택하고 붙여넣으세요.", "Copié. Choisissez un dossier et collez.", "Copiado. Seleccione una carpeta y pegue.", "Copiato. Scegli una cartella e incolla.", "コピーしました。貼り付け先を選んでください。", "Kopiert. Zielordner wählen und einfügen.", "Скопировано. Выберите папку и вставьте."});
        addStringInner("Paste completed", new String[]{"Paste completed.", "粘贴完成。", "貼上完成。", "붙여넣기가 완료되었습니다.", "Collage terminé.", "Pegado completado.", "Incollaggio completato.", "貼り付けが完了しました。", "Einfügen abgeschlossen.", "Вставка завершена."});
        addStringInner("Nothing to paste here", new String[]{"Nothing to paste here.", "没有需要粘贴到此处的文件。", "沒有需要貼到此處的檔案。", "여기에 붙여넣을 항목이 없습니다.", "Rien à coller ici.", "No hay nada que pegar aquí.", "Niente da incollare qui.", "ここに貼り付けるものはありません。", "Hier gibt es nichts einzufügen.", "Здесь нечего вставлять."});
        addStringInner("File clipboard is empty", new String[]{"The file clipboard is empty.", "文件剪贴板为空。", "檔案剪貼簿是空的。", "파일 클립보드가 비어 있습니다.", "Le presse-papiers de fichiers est vide.", "El portapapeles de archivos está vacío.", "Gli appunti dei file sono vuoti.", "ファイルのクリップボードは空です。", "Die Datei-Zwischenablage ist leer.", "Буфер обмена файлами пуст."});
        addStringInner("Please select a file or folder", new String[]{"Please select a file or folder.", "请选择文件或文件夹。", "請選擇檔案或資料夾。", "파일 또는 폴더를 선택하세요.", "Sélectionnez un fichier ou un dossier.", "Seleccione un archivo o una carpeta.", "Seleziona un file o una cartella.", "ファイルまたはフォルダーを選択してください。", "Bitte eine Datei oder einen Ordner auswählen.", "Выберите файл или папку."});
        addStringInner("Please select a folder", new String[]{"Please select a folder.", "请选择文件夹。", "請選擇資料夾。", "폴더를 선택하세요.", "Sélectionnez un dossier.", "Seleccione una carpeta.", "Seleziona una cartella.", "フォルダーを選択してください。", "Bitte einen Ordner auswählen.", "Выберите папку."});
        addStringInner("Paste failed", new String[]{"Paste failed:", "粘贴失败：", "貼上失敗：", "붙여넣기 실패:", "Échec du collage :", "Error al pegar:", "Incollaggio non riuscito:", "貼り付けに失敗しました：", "Einfügen fehlgeschlagen:", "Не удалось вставить:"});
        addStringInner("Some files could not be pasted", new String[]{"Some items could not be pasted:", "部分文件或文件夹粘贴失败：", "部分檔案或資料夾貼上失敗：", "일부 항목을 붙여넣지 못했습니다:", "Certains éléments n'ont pas pu être collés :", "No se pudieron pegar algunos elementos:", "Impossibile incollare alcuni elementi:", "一部の項目を貼り付けできませんでした：", "Einige Elemente konnten nicht eingefügt werden:", "Не удалось вставить некоторые элементы:"});
        addStringInner("Source does not exist", new String[]{"Source does not exist", "源文件不存在", "來源檔案不存在", "원본이 존재하지 않습니다", "La source n'existe pas", "El origen no existe", "L'origine non esiste", "元のファイルが存在しません", "Quelle existiert nicht", "Источник не существует"});
        addStringInner("Cannot copy symbolic link", new String[]{"Cannot copy symbolic link", "无法复制符号链接", "無法複製符號連結", "심볼릭 링크를 복사할 수 없습니다", "Impossible de copier le lien symbolique", "No se puede copiar el enlace simbólico", "Impossibile copiare il collegamento simbolico", "シンボリックリンクをコピーできません", "Symbolischer Link kann nicht kopiert werden", "Не удалось скопировать символическую ссылку"});
        addStringInner("Cannot paste a folder into itself", new String[]{"Cannot paste a folder into itself", "不能将文件夹粘贴到自身或其子文件夹中", "不能將資料夾貼到自身或其子資料夾中", "폴더를 자신 또는 하위 폴더에 붙여넣을 수 없습니다", "Impossible de coller un dossier dans lui-même", "No se puede pegar una carpeta dentro de sí misma", "Impossibile incollare una cartella al suo interno", "フォルダーを自身やそのサブフォルダーに貼り付けできません", "Ein Ordner kann nicht in sich selbst eingefügt werden", "Нельзя вставить папку в саму себя"});
        addStringInner("Copied, but could not remove the source", new String[]{"Copied, but could not remove the source", "已复制，但无法删除源文件", "已複製，但無法刪除來源檔案", "복사했지만 원본을 삭제할 수 없습니다", "Copié, mais impossible de supprimer la source", "Copiado, pero no se pudo eliminar el origen", "Copiato, ma impossibile eliminare l'origine", "コピーしましたが、元のファイルを削除できません", "Kopiert, aber die Quelle konnte nicht gelöscht werden", "Скопировано, но не удалось удалить источник"});
        addStringInner("Cannot create folder", new String[]{"Cannot create folder", "无法创建文件夹", "無法建立資料夾", "폴더를 만들 수 없습니다", "Impossible de créer le dossier", "No se puede crear la carpeta", "Impossibile creare la cartella", "フォルダーを作成できません", "Ordner kann nicht erstellt werden", "Не удалось создать папку"});
        addStringInner("Cannot read folder", new String[]{"Cannot read folder", "无法读取文件夹", "無法讀取資料夾", "폴더를 읽을 수 없습니다", "Impossible de lire le dossier", "No se puede leer la carpeta", "Impossibile leggere la cartella", "フォルダーを読み取れません", "Ordner kann nicht gelesen werden", "Не удалось прочитать папку"});
        addStringInner("Cannot copy folder", new String[]{"Cannot copy folder", "无法复制文件夹", "無法複製資料夾", "폴더를 복사할 수 없습니다", "Impossible de copier le dossier", "No se puede copiar la carpeta", "Impossibile copiare la cartella", "フォルダーをコピーできません", "Ordner kann nicht kopiert werden", "Не удалось скопировать папку"});
        addStringInner("Destination already exists", new String[]{"Destination already exists", "目标已存在", "目標已存在", "대상이 이미 존재합니다", "La destination existe déjà", "El destino ya existe", "La destinazione esiste già", "保存先は既に存在します", "Ziel existiert bereits", "Объект назначения уже существует"});
        addStringInner("Cannot copy file", new String[]{"Cannot copy file", "无法复制文件", "無法複製檔案", "파일을 복사할 수 없습니다", "Impossible de copier le fichier", "No se puede copiar el archivo", "Impossibile copiare il file", "ファイルをコピーできません", "Datei kann nicht kopiert werden", "Не удалось скопировать файл"});
        addStringInner("Perform", new String[]{"Perform", "执行", "執行", "수행하다", "Effectuer", "Realizar", "Eseguire", "実行する", "Durchführen", "Выполнять"});
        addStringInner("Cancel", new String[]{"Cancel", "取消", "取消", "취소하다", "Annuler", "Cancelar", "Annullare", "キャンセル", "Abbrechen", "Отменить"});
        addStringInner("Ok", new String[]{"Ok", "确定", "確認", "확인하다", "Confirmer", "Confirmar", "Confermare", "確認する", "Bestätigen", "Подтвердить"});
        addStringInner("Save to album", new String[]{"Save to album", "存入相册", "存入相冊", "앨범에 저장하기", "Enregistrer dans l'album", "Guardar en el álbum", "Salva nell'album", "アルバムに保存する", "In das Album speichern", "Сохранить в альбоме"});
        addStringInner("Message", new String[]{"Message", "消息", "訊息", "메시지", "Message", "Mensaje", "Messaggio", "メッセージ", "Nachricht", "Сообщение"});
        addStringInner("Do you sure delete :", new String[]{"Do you sure delete: ", "你要删除文件或目录： ", "你要刪除檔案或目錄： ", "파일 또는 디렉토리를 삭제하려고 합니다: ", "Vous êtes sur le point de supprimer le fichier ou le répertoire :", "Estás a punto de eliminar el archivo o directorio:", "Stai per eliminare il file o la directory:", "あなたはファイルまたはディレクトリを削除しようとしています: ", "Sie sind im Begriff, die Datei oder das Verzeichnis zu löschen:", "Вы собираетесь удалить файл или каталог: "});
        addStringInner("Create new folder :", new String[]{"Name for the new folder to be created:", "创建新文件夹名称： ", "建立新資料夾名稱： ", "새 폴더의 이름: ", "Nom du nouveau dossier à créer :", "Nombre de la nueva carpeta a crear:", "Nome per la nuova cartella da creare:", "作成する新しいフォルダの名前:", "Name für den neu zu erstellenden Ordner:", "Имя нового создаваемого каталога:"});
        addStringInner("Folder Name", new String[]{"Folder Name", "文件夹名称", "資料夾名稱", "폴더 이름", "Nom du dossier", "Nombre de la carpeta", "Nome della cartella", "フォルダ名", "Ordnername", "Имя папки"});
        addStringInner("Delete", new String[]{"Delete", "删除", "刪除", "삭제", "Supprimer", "Eliminar", "Eliminare", "削除", "Löschen", "Удалить"});
        addStringInner("Pick Media File", new String[]{"Pick Media File","选择媒体文件","選擇媒體檔案","미디어 파일 선택","Choisir un fichier multimédia","Seleccionar archivo multimedia","Seleziona file multimediale","メディアファイルを選択","Medien-Datei auswählen","Выберите медиафайл"});
    }

    static public int getSupportedLang() {
        return LANG_NAMES.length;
    }

    static public void setCurLang(int langType) {
        cur_lang = langType;
    }

    static public int getCurLang() {
        return cur_lang;
    }

    static public String getString(String appId, String key) {
        return getString(appId, key, cur_lang);
    }

    static private void addStringInner(String key, String[] values) {
        if (key != null && values != null) {
            lang.put(key, values);
        }
    }

    static public void addString(String appId, String key, String[] values) {
        if (appId != null && key != null && values != null) {
            Map<String, String[]> ext = app2ext.get(appId);
            if (ext == null) {
                ext = new HashMap();
                app2ext.put(appId, ext);
            }
            ext.put(key, values);
        }
    }

    static public String getString(String appId, String key, int langType) {
        String[] ss = null;
        Map<String, String[]> ext = app2ext.get(appId);
        if (ext != null) {
            ss = ext.get(key);
        }
        if (ss == null) {
            ss = lang.get(key);
        }
        if (ss == null) {
            return key;
        }
        if (langType < 0 || langType >= ss.length) {
            return ss[ID_ENG];
        }
        return ss[langType];
    }

    static public void clear(String appId) {
        Map<String, String[]> ext = app2ext.get(appId);
        if (ext != null) {
            app2ext.remove(appId);
        }
    }

    public static String getLangCode(int lang) {
        if (lang >= 0 && lang < LANG_CODES.length) {
            return LANG_CODES[lang];
        } else {
            return LANG_CODES[ID_ENG];
        }
    }

    public static String getLangName(int lang) {
        if (lang >= 0 && lang < LANG_NAMES.length) {
            return LANG_NAMES[lang];
        } else {
            return LANG_NAMES[ID_ENG];
        }
    }

    public static int getIdByShortName(String sysLang) {
        int lang = ID_ENG;
        for (int i = 0; i < LANG_CODES_SHORT.length; i++) {
            if (sysLang.equalsIgnoreCase(LANG_CODES_SHORT[i])) {
                lang = i;
                break;
            }
        }
        return lang;
    }


    /**
     * register String resources
     * json format:
     * <pre>
     * {
     *   "lang": {
     *     "STR_Save": [
     *       "Save",
     *       "退出",
     *       "退出"
     *     ],
     *     "STR_Browse": [
     *       "Browse",
     *       "浏览",
     *       "瀏覽"
     *     ]
     *   }
     * }
     * </pre>
     *
     * @param appId
     * @param jsonStr
     */
    public static LangBean regJsonStrings(String appId, String jsonStr) {

        JsonParser<LangBean> parser = new JsonParser<>();
        LangBean langBean = parser.deserial(jsonStr, LangBean.class);

        for (String key : langBean.getLang().keySet()) {
            GLanguage.addString(appId, key, langBean.getLang().get(key));
        }
        return langBean;
    }

}
