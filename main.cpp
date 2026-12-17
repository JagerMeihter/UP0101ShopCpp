using namespace System;
using namespace System::IO;
using namespace System::Data;
using namespace System::Data::SqlClient;
using namespace System::Drawing;
using namespace System::Windows::Forms;

ref class Item
{
public:
    int id;
    String^ name;
    Item(int i, String^ n) : id(i), name(n) {}
    virtual String^ ToString() override { return name; }
};

ref class App abstract sealed
{
public:
    static String^ Server = "Server=.\\MSSQLSERVER01;Database=ShopDb;Integrated Security=True";

    static DataTable^ Query(String^ sql, ... array<Object^>^ args)
    {
        SqlDataAdapter^ adapter = gcnew SqlDataAdapter(sql, Server);
        for (int i = 0; i < args->Length; i++)
            adapter->SelectCommand->Parameters->AddWithValue("@p" + i, args[i] ? args[i] : (Object^)DBNull::Value);
        DataTable^ table = gcnew DataTable();
        adapter->Fill(table);
        return table;
    }

    static String^ Local(String^ file) { return Path::Combine(Application::StartupPath, file); }

    // Копия в памяти не блокирует файл фотографии
    static Image^ Load(String^ file)
    {
        if (!File::Exists(Local(file)))
            return nullptr;
        MemoryStream^ stream = gcnew MemoryStream(File::ReadAllBytes(Local(file)));
        return gcnew Bitmap(Image::FromStream(stream));
    }

    static void Setup(Form^ form, String^ title, int width, int height)
    {
        form->Text = title;
        form->ClientSize = System::Drawing::Size(width, height);
        form->Font = gcnew System::Drawing::Font("Times New Roman", 12);
        form->BackColor = Color::White;
        form->StartPosition = FormStartPosition::CenterScreen;
        if (File::Exists(Local("Resources\\icon.ico")))
            form->Icon = gcnew System::Drawing::Icon(Local("Resources\\icon.ico"));
    }

    static void Button(Control^ parent, String^ text, EventHandler^ handler)
    {
        System::Windows::Forms::Button^ button = gcnew System::Windows::Forms::Button();
        button->Text = text;
        button->AutoSize = true;
        button->BackColor = ColorTranslator::FromHtml("#00FA9A");
        button->Click += handler;
        parent->Controls->Add(button);
    }

    static void Error(String^ text) { MessageBox::Show(text, "Ошибка", MessageBoxButtons::OK, MessageBoxIcon::Error); }

    static bool Confirm()
    {
        return MessageBox::Show("Удалить запись? Действие нельзя отменить.", "Предупреждение",
            MessageBoxButtons::YesNo, MessageBoxIcon::Warning) == System::Windows::Forms::DialogResult::Yes;
    }

    static void OnError(Object^ sender, System::Threading::ThreadExceptionEventArgs^ e)
    {
        Error(e->Exception->Message + "\nПроверьте введённые данные и подключение к SQL Server.");
    }
};

// Общая основа форм редактирования
ref class EditForm abstract : Form
{
protected:
    int id;
    FlowLayoutPanel^ panel;

    EditForm(int key, String^ title) : id(key)
    {
        App::Setup(this, title, 380, 700);
        panel = gcnew FlowLayoutPanel();
        panel->Dock = DockStyle::Fill;
        panel->FlowDirection = FlowDirection::TopDown;
        panel->WrapContents = false;
        panel->AutoScroll = true;
        Controls->Add(panel);
    }

    Control^ Add(String^ title, Control^ control)
    {
        Label^ label = gcnew Label();
        label->Text = title;
        label->AutoSize = true;
        control->Width = 320;
        panel->Controls->Add(label);
        panel->Controls->Add(control);
        return control;
    }

    ComboBox^ Combo(String^ title, String^ table, Object^ selected)
    {
        ComboBox^ box = gcnew ComboBox();
        box->DropDownStyle = ComboBoxStyle::DropDownList;
        for each (DataRow^ r in App::Query("SELECT id, name FROM " + table)->Rows)
        {
            box->Items->Add(gcnew Item(Convert::ToInt32(r["id"]), r["name"]->ToString()));
            if (selected && Convert::ToInt32(selected) == Convert::ToInt32(r["id"]))
                box->SelectedIndex = box->Items->Count - 1;
        }
        Add(title, box);
        return box;
    }

    void Buttons()
    {
        App::Button(panel, "Сохранить", gcnew EventHandler(this, &EditForm::OnSave));
        App::Button(panel, "Назад", gcnew EventHandler(this, &EditForm::OnBack));
        if (id != 0)
            App::Button(panel, "Удалить", gcnew EventHandler(this, &EditForm::OnDelete));
    }

    void Done() { this->DialogResult = System::Windows::Forms::DialogResult::OK; }
    void OnBack(Object^ s, EventArgs^ e) { Close(); }
    virtual void OnSave(Object^ s, EventArgs^ e) abstract;
    virtual void OnDelete(Object^ s, EventArgs^ e) abstract;
};

ref class OrderEdit : EditForm
{
    TextBox^ article;
    TextBox^ address;
    ComboBox^ status;
    DateTimePicker^ ordered;
    DateTimePicker^ delivered;
public:
    OrderEdit(int key) : EditForm(key, key ? gcnew String(L"Редактирование заказа") : gcnew String(L"Добавление заказа"))
    {
        DataRow^ r = key ? App::Query("SELECT * FROM orders WHERE id=@p0", key)->Rows[0] : nullptr;
        article = (TextBox^)Add("Артикул", gcnew TextBox());
        status = Combo("Статус заказа", "statuses", r ? r["status_id"] : nullptr);
        address = (TextBox^)Add("Адрес пункта выдачи", gcnew TextBox());
        ordered = (DateTimePicker^)Add("Дата заказа", gcnew DateTimePicker());
        delivered = (DateTimePicker^)Add("Дата выдачи", gcnew DateTimePicker());
        if (r)
        {
            article->Text = r["article"]->ToString();
            address->Text = r["address"]->ToString();
            ordered->Value = Convert::ToDateTime(r["order_date"]);
            delivered->Value = Convert::ToDateTime(r["delivery_date"]);
        }
        Buttons();
    }
protected:
    virtual void OnSave(Object^ s, EventArgs^ e) override
    {
        if (String::IsNullOrWhiteSpace(article->Text) || String::IsNullOrWhiteSpace(address->Text) || !status->SelectedItem)
        {
            App::Error("Заполните артикул, статус и адрес.");
            return;
        }
        if (delivered->Value.Date < ordered->Value.Date)
        {
            App::Error("Дата выдачи раньше даты заказа. Исправьте даты.");
            return;
        }
        if (App::Query("SELECT 1 FROM orders WHERE article=@p0 AND id<>@p1", article->Text, id)->Rows->Count > 0)
        {
            App::Error("Такой артикул уже есть. Введите другой.");
            return;
        }
        App::Query("IF @p0=0 INSERT INTO orders(article,status_id,address,order_date,delivery_date) VALUES(@p1,@p2,@p3,@p4,@p5) "
            "ELSE UPDATE orders SET article=@p1,status_id=@p2,address=@p3,order_date=@p4,delivery_date=@p5 WHERE id=@p0",
            id, article->Text, safe_cast<Item^>(status->SelectedItem)->id, address->Text, ordered->Value.Date, delivered->Value.Date);
        Done();
    }
    virtual void OnDelete(Object^ s, EventArgs^ e) override
    {
        if (!App::Confirm())
            return;
        App::Query("DELETE FROM orders WHERE id=@p0", id);
        Done();
    }
};

ref class ProductEdit : EditForm
{
    TextBox^ title;
    TextBox^ about;
    TextBox^ supplier;
    TextBox^ unit;
    ComboBox^ category;
    ComboBox^ maker;
    NumericUpDown^ price;
    NumericUpDown^ quantity;
    NumericUpDown^ discount;
    PictureBox^ photo;
    String^ oldPhoto;
    String^ source;

    NumericUpDown^ Number(String^ text, int max)
    {
        NumericUpDown^ box = gcnew NumericUpDown();
        box->Maximum = max;
        Add(text, box);
        return box;
    }
public:
    ProductEdit(int key) : EditForm(key, key ? gcnew String(L"Редактирование товара") : gcnew String(L"Добавление товара"))
    {
        DataRow^ r = key ? App::Query("SELECT p.*, s.name supplier FROM products p JOIN suppliers s ON s.id=p.supplier_id WHERE p.id=@p0", key)->Rows[0] : nullptr;
        if (r)
        {
            TextBox^ number = (TextBox^)Add("ID", gcnew TextBox());
            number->Text = key.ToString();
            number->ReadOnly = true;
        }
        photo = (PictureBox^)Add("Фото", gcnew PictureBox());
        photo->Height = 200;
        photo->SizeMode = PictureBoxSizeMode::Zoom;
        App::Button(panel, "Выбрать фото", gcnew EventHandler(this, &ProductEdit::OnChoose));
        title = (TextBox^)Add("Наименование", gcnew TextBox());
        category = Combo("Категория", "categories", r ? r["category_id"] : nullptr);
        about = (TextBox^)Add("Описание", gcnew TextBox());
        maker = Combo("Производитель", "manufacturers", r ? r["manufacturer_id"] : nullptr);
        supplier = (TextBox^)Add("Поставщик", gcnew TextBox());
        price = Number("Цена", 10000000);
        price->DecimalPlaces = 2;
        unit = (TextBox^)Add("Единица измерения", gcnew TextBox());
        quantity = Number("Количество", 1000000);
        discount = Number("Скидка, %", 100);
        if (r)
        {
            title->Text = r["name"]->ToString();
            about->Text = r["description"]->ToString();
            supplier->Text = r["supplier"]->ToString();
            unit->Text = r["unit"]->ToString();
            price->Value = Convert::ToDecimal(r["price"]);
            quantity->Value = Convert::ToDecimal(r["quantity"]);
            discount->Value = Convert::ToDecimal(r["discount"]);
            oldPhoto = r["photo"]->ToString();
        }
        photo->Image = String::IsNullOrEmpty(oldPhoto) ? nullptr : App::Load(oldPhoto);
        if (!photo->Image)
            photo->Image = App::Load("Resources\\picture.png");
        Buttons();
    }
protected:
    void OnChoose(Object^ s, EventArgs^ e)
    {
        OpenFileDialog^ dialog = gcnew OpenFileDialog();
        dialog->Filter = "Изображения|*.png;*.jpg;*.jpeg;*.bmp";
        if (dialog->ShowDialog() != System::Windows::Forms::DialogResult::OK)
            return;
        source = dialog->FileName;
        photo->Image = App::Load(source);
    }
    virtual void OnSave(Object^ s, EventArgs^ e) override
    {
        if (String::IsNullOrWhiteSpace(title->Text) || String::IsNullOrWhiteSpace(supplier->Text) || String::IsNullOrWhiteSpace(unit->Text)
            || !category->SelectedItem || !maker->SelectedItem)
        {
            App::Error("Заполните наименование, категорию, производителя, поставщика и единицу измерения.");
            return;
        }
        String^ file = oldPhoto;
        if (source)
        {
            Directory::CreateDirectory(App::Local("images"));
            file = "images\\" + Guid::NewGuid().ToString() + ".png";
            Image^ full = App::Load(source);
            double scale = Math::Min(1.0, Math::Min(300.0 / full->Width, 200.0 / full->Height));
            Bitmap^ small = gcnew Bitmap(full, Math::Max(1, (int)(full->Width * scale)), Math::Max(1, (int)(full->Height * scale)));
            small->Save(App::Local(file), System::Drawing::Imaging::ImageFormat::Png);
        }
        App::Query("IF NOT EXISTS (SELECT 1 FROM suppliers WHERE name=@p0) INSERT INTO suppliers(name) VALUES(@p0)", supplier->Text);
        App::Query("DECLARE @s BIGINT=(SELECT id FROM suppliers WHERE name=@p5); "
            "IF @p0=0 INSERT INTO products(name,category_id,description,manufacturer_id,supplier_id,price,unit,quantity,discount,photo) "
            "VALUES(@p1,@p2,@p3,@p4,@s,@p6,@p7,@p8,@p9,@p10) "
            "ELSE UPDATE products SET name=@p1,category_id=@p2,description=@p3,manufacturer_id=@p4,supplier_id=@s,price=@p6,unit=@p7,quantity=@p8,discount=@p9,photo=@p10 WHERE id=@p0",
            id, title->Text, safe_cast<Item^>(category->SelectedItem)->id, about->Text, safe_cast<Item^>(maker->SelectedItem)->id,
            supplier->Text, price->Value, unit->Text, (int)quantity->Value, (int)discount->Value, file);
        if (source && !String::IsNullOrEmpty(oldPhoto))
            File::Delete(App::Local(oldPhoto));
        Done();
    }
    virtual void OnDelete(Object^ s, EventArgs^ e) override
    {
        if (App::Query("SELECT 1 FROM order_items WHERE product_id=@p0", id)->Rows->Count > 0)
        {
            App::Error("Товар есть в заказе, удалить его нельзя.");
            return;
        }
        if (!App::Confirm())
            return;
        App::Query("DELETE FROM products WHERE id=@p0", id);
        if (!String::IsNullOrEmpty(oldPhoto))
            File::Delete(App::Local(oldPhoto));
        Done();
    }
};

// Общая основа списков: верхняя панель и прокручиваемые карточки
ref class ListForm abstract : Form
{
protected:
    String^ role;
    FlowLayoutPanel^ list;
    FlowLayoutPanel^ top;

    ListForm(String^ userRole, String^ title) : role(userRole)
    {
        App::Setup(this, title, 900, 650);
        list = gcnew FlowLayoutPanel();
        list->Dock = DockStyle::Fill;
        list->AutoScroll = true;
        top = gcnew FlowLayoutPanel();
        top->Dock = DockStyle::Top;
        top->AutoSize = true;
        top->BackColor = ColorTranslator::FromHtml("#7FFF00");
        Controls->Add(list);
        Controls->Add(top);
        App::Button(top, "Назад", gcnew EventHandler(this, &ListForm::OnBack));
    }

    void Clear()
    {
        while (list->Controls->Count > 0)
            delete list->Controls[0];
    }

    Label^ Text_(Control^ card, String^ text, int x, int width)
    {
        Label^ label = gcnew Label();
        label->Text = text;
        label->SetBounds(x, 5, width, card->Height - 10);
        card->Controls->Add(label);
        return label;
    }

    Panel^ Card(int key, int height)
    {
        Panel^ card = gcnew Panel();
        card->Size = System::Drawing::Size(850, height);
        card->BorderStyle = System::Windows::Forms::BorderStyle::FixedSingle;
        card->Tag = key;
        list->Controls->Add(card);
        return card;
    }

    void Clickable(Panel^ card)
    {
        if (role != "admin")
            return;
        card->Click += gcnew EventHandler(this, &ListForm::OnCard);
        for each (Control^ child in card->Controls)
        {
            child->Tag = card->Tag;
            child->Click += gcnew EventHandler(this, &ListForm::OnCard);
        }
    }

    void OnCard(Object^ s, EventArgs^ e) { Edit((int)safe_cast<Control^>(s)->Tag); }
    void OnAdd(Object^ s, EventArgs^ e) { Edit(0); }
    void OnBack(Object^ s, EventArgs^ e) { Close(); }
    virtual void Edit(int key) abstract;
};

ref class Orders : ListForm
{
public:
    Orders(String^ userRole) : ListForm(userRole, "Заказы")
    {
        if (role == "admin")
            App::Button(top, "Добавить заказ", gcnew EventHandler(this, &Orders::OnAdd));
        Render();
    }
protected:
    void Render()
    {
        Clear();
        for each (DataRow^ r in App::Query("SELECT o.*, s.name status FROM orders o JOIN statuses s ON s.id=o.status_id")->Rows)
        {
            Panel^ card = Card(Convert::ToInt32(r["id"]), 110);
            Text_(card, String::Format("{0}\n{1}\n{2}\n{3:d}", r["article"], r["status"], r["address"], r["order_date"]), 10, 600);
            Text_(card, String::Format("Дата доставки\n{0:d}", r["delivery_date"]), 650, 180);
            Clickable(card);
        }
    }
    virtual void Edit(int key) override
    {
        OrderEdit^ form = gcnew OrderEdit(key);
        if (form->ShowDialog() == System::Windows::Forms::DialogResult::OK)
            Render();
    }
};

ref class Products : ListForm
{
    TextBox^ search;
    ComboBox^ supplier;
    ComboBox^ sort;
public:
    Products(String^ fio, String^ userRole) : ListForm(userRole, "Список товаров")
    {
        search = gcnew TextBox();
        search->Width = 200;
        supplier = gcnew ComboBox();
        supplier->DropDownStyle = ComboBoxStyle::DropDownList;
        sort = gcnew ComboBox();
        sort->DropDownStyle = ComboBoxStyle::DropDownList;
        sort->Width = 220;
        sort->Items->AddRange(gcnew array<Object^> { "Без сортировки", "Количество по возрастанию", "Количество по убыванию" });
        sort->SelectedIndex = 0;
        LoadSuppliers();
        if (role == "admin" || role == "manager")
        {
            Label^ hint = gcnew Label();
            hint->Text = "Поиск:";
            hint->AutoSize = true;
            top->Controls->Add(hint);
            top->Controls->Add(search);
            top->Controls->Add(supplier);
            top->Controls->Add(sort);
            search->TextChanged += gcnew EventHandler(this, &Products::OnFilter);
            supplier->SelectedIndexChanged += gcnew EventHandler(this, &Products::OnFilter);
            sort->SelectedIndexChanged += gcnew EventHandler(this, &Products::OnFilter);
            App::Button(top, "Заказы", gcnew EventHandler(this, &Products::OnOrders));
        }
        if (role == "admin")
            App::Button(top, "Добавить товар", gcnew EventHandler(this, &Products::OnAdd));
        Label^ user = gcnew Label();
        user->Text = fio;
        user->Dock = DockStyle::Top;
        user->TextAlign = ContentAlignment::MiddleRight;
        Controls->Add(user);
        Render();
    }
protected:
    void LoadSuppliers()
    {
        String^ selected = supplier->Text;
        supplier->Items->Clear();
        supplier->Items->Add("Все поставщики");
        for each (DataRow^ r in App::Query("SELECT name FROM suppliers ORDER BY name")->Rows)
            supplier->Items->Add(r["name"]->ToString());
        supplier->SelectedIndex = Math::Max(0, supplier->FindStringExact(selected));
    }
    bool Matches(DataRow^ r)
    {
        if (supplier->SelectedIndex > 0 && r["supplier"]->ToString() != supplier->Text)
            return false;
        String^ all = String::Join("\n", r["name"], r["category"], r["description"], r["maker"], r["supplier"], r["unit"]);
        for each (String^ word in search->Text->Split(L' '))
            if (all->IndexOf(word, StringComparison::CurrentCultureIgnoreCase) < 0)
                return false;
        return true;
    }
    void Render()
    {
        Clear();
        String^ sql = "SELECT p.*, c.name category, m.name maker, s.name supplier FROM products p "
            "JOIN categories c ON c.id=p.category_id JOIN manufacturers m ON m.id=p.manufacturer_id JOIN suppliers s ON s.id=p.supplier_id";
        if (sort->SelectedIndex == 1)
            sql += " ORDER BY p.quantity";
        if (sort->SelectedIndex == 2)
            sql += " ORDER BY p.quantity DESC";
        for each (DataRow^ r in App::Query(sql)->Rows)
        {
            if (!Matches(r))
                continue;
            int sale = Convert::ToInt32(r["discount"]);
            double price = Convert::ToDouble(r["price"]);
            Panel^ card = Card(Convert::ToInt32(r["id"]), 200);
            if (Convert::ToInt32(r["quantity"]) == 0)
                card->BackColor = Color::LightBlue;
            else if (sale > 15)
                card->BackColor = ColorTranslator::FromHtml("#2E8B57");
            PictureBox^ photo = gcnew PictureBox();
            photo->SetBounds(10, 25, 180, 140);
            photo->SizeMode = PictureBoxSizeMode::Zoom;
            String^ file = r["photo"]->ToString();
            photo->Image = file == "" ? nullptr : App::Load(file);
            if (!photo->Image)
                photo->Image = App::Load("Resources\\picture.png");
            card->Controls->Add(photo);
            String^ about = r["description"]->ToString();
            if (about->Length > 35)
                about = about->Substring(0, 35) + "...";
            Text_(card, String::Format("{0} | {1}\nОписание товара: {2}\nПроизводитель: {3}\nПоставщик: {4}\n\nЕдиница измерения: {5}\nКоличество на складе: {6}",
                r["category"], r["name"], about, r["maker"], r["supplier"], r["unit"], r["quantity"]), 200, 500);
            // Цена выводится на месте пустой строки, чтобы перечеркнуть только цену
            Label^ old = gcnew Label();
            old->Text = String::Format("Цена: {0:F2}", price);
            old->AutoSize = true;
            old->Location = Point(200, 5 + 4 * Font->Height);
            card->Controls->Add(old);
            old->BringToFront();
            if (sale > 0)
            {
                old->ForeColor = Color::Red;
                old->Font = gcnew System::Drawing::Font(Font, FontStyle::Strikeout);
                Label^ total = gcnew Label();
                total->Text = String::Format("{0:F2}", price * (100 - sale) / 100);
                total->AutoSize = true;
                total->ForeColor = Color::Black;
                total->Location = Point(360, old->Top);
                card->Controls->Add(total);
                total->BringToFront();
            }
            Text_(card, "Скидка\n" + sale + "%", 730, 100);
            Clickable(card);
        }
    }
    void OnFilter(Object^ s, EventArgs^ e) { Render(); }
    void OnOrders(Object^ s, EventArgs^ e) { (gcnew Orders(role))->ShowDialog(); }
    virtual void Edit(int key) override
    {
        ProductEdit^ form = gcnew ProductEdit(key);
        if (form->ShowDialog() != System::Windows::Forms::DialogResult::OK)
            return;
        LoadSuppliers();
        Render();
    }
};

ref class LoginForm : Form
{
    TextBox^ login;
    TextBox^ password;

    void Open(String^ fio, String^ role)
    {
        password->Clear();
        Hide();
        (gcnew Products(fio, role))->ShowDialog();
        Show();
    }
    void OnEnter(Object^ s, EventArgs^ e)
    {
        DataTable^ users = App::Query("SELECT fio, role FROM users WHERE login=@p0 AND password=@p1", login->Text, password->Text);
        if (users->Rows->Count == 0)
        {
            App::Error("Неверный логин или пароль. Проверьте раскладку и повторите ввод.");
            return;
        }
        Open(users->Rows[0]["fio"]->ToString(), users->Rows[0]["role"]->ToString());
    }
    void OnGuest(Object^ s, EventArgs^ e) { Open("Гость", "guest"); }
public:
    LoginForm()
    {
        App::Setup(this, "Авторизация", 320, 340);
        FlowLayoutPanel^ panel = gcnew FlowLayoutPanel();
        panel->Dock = DockStyle::Fill;
        panel->FlowDirection = FlowDirection::TopDown;
        PictureBox^ logo = gcnew PictureBox();
        logo->Size = System::Drawing::Size(300, 110);
        logo->SizeMode = PictureBoxSizeMode::Zoom;
        logo->Image = App::Load("Resources\\logo.png");
        login = gcnew TextBox();
        login->Width = 300;
        password = gcnew TextBox();
        password->Width = 300;
        password->UseSystemPasswordChar = true;
        Label^ first = gcnew Label();
        first->Text = "Логин";
        Label^ second = gcnew Label();
        second->Text = "Пароль";
        panel->Controls->AddRange(gcnew array<Control^> { logo, first, login, second, password });
        App::Button(panel, "Войти", gcnew EventHandler(this, &LoginForm::OnEnter));
        App::Button(panel, "Войти как гость", gcnew EventHandler(this, &LoginForm::OnGuest));
        Controls->Add(panel);
    }
};

[STAThread]
int main()
{
    Application::EnableVisualStyles();
    Application::ThreadException += gcnew System::Threading::ThreadExceptionEventHandler(&App::OnError);
    Application::Run(gcnew LoginForm());
    return 0;
}
