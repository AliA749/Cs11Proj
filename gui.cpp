// Qt window for Fill Helper. All math and saving lives in core.cpp.
#include "core.h"
#include "photo.h"
#include <QApplication>
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QMenu>
#include <QMouseEvent>
#include <QDir>
#include <cmath>
#include <algorithm>
#include <cassert>
#include <vector>
using namespace std;

static QString num(double v, int decimals = 2){ return QString::number(v, 'f', decimals); }

// ---------- 2D / 3D diagram ----------

class DiagramWidget : public QWidget{
public:
    DiagramWidget(){ setMinimumSize(320, 360); }

    void setView3D(bool on){
        view3D = on;
        setCursor(on ? Qt::SizeVerCursor : Qt::ArrowCursor);
        update();
    }

    void setData(const Container* c, double ml){
        container = c ? *c : Container{};
        hasContainer = c != nullptr;
        amountML = ml;
        update(); // ask Qt to repaint
    }

protected:
    void paintEvent(QPaintEvent*) override{
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), palette().base());

        if(!hasContainer){
            p.drawText(rect(), Qt::AlignCenter, "Pick an item on the left,\nor add a new one.");
            return;
        }
        if(view3D){ paint3D(p); return; }

        // fit the container in the widget, leaving room for labels
        const double leftRoom = 60, rightRoom = 150, topRoom = 30, bottomRoom = 40;
        double scale = min((width() - leftRoom - rightRoom) / container.innerDiameterCM,
                           (height() - topRoom - bottomRoom) / container.heightCM);
        double w = container.innerDiameterCM * scale, h = container.heightCM * scale;
        QRectF body(leftRoom + (width() - leftRoom - rightRoom - w) / 2, topRoom, w, h);

        double fillCM = fillHeight(container, amountML);
        bool overflow = fillCM > container.heightCM;
        double fillPx = min(fillCM, container.heightCM) * scale;
        if(amountML > 0 && fillPx < 2) fillPx = 2; // keep tiny amounts visible

        // container shape: open top, rounded bottom
        QPainterPath shape;
        shape.addRoundedRect(body, min(12.0, w / 4), min(12.0, w / 4));

        // fill
        p.save();
        p.setClipPath(shape);
        QRectF fill(body.left(), body.bottom() - fillPx, w, fillPx);
        QLinearGradient grad(fill.topLeft(), fill.topRight());
        QColor base = overflow ? QColor(220, 70, 60) : QColor(60, 140, 220);
        grad.setColorAt(0, base.lighter(130));
        grad.setColorAt(0.5, base);
        grad.setColorAt(1, base.darker(120));
        p.fillRect(fill, grad);
        p.restore();

        // outline
        p.setPen(QPen(palette().text().color(), 2));
        p.drawPath(shape);

        // ruler on the left, a tick every cm, a label every 5 cm
        p.setPen(QPen(palette().text().color(), 1));
        double rulerX = body.left() - 12;
        p.drawLine(QPointF(rulerX, body.top()), QPointF(rulerX, body.bottom()));
        int step = container.heightCM > 60 ? 10 : 1;
        for(int cm = 0; cm <= container.heightCM; cm += step){
            double y = body.bottom() - cm * scale;
            bool major = cm % (5 * step) == 0;
            p.drawLine(QPointF(rulerX - (major ? 8 : 4), y), QPointF(rulerX, y));
            if(major) p.drawText(QRectF(rulerX - 50, y - 8, 38, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(cm));
        }
        p.drawText(QRectF(rulerX - 50, body.top() - 24, 50, 16), Qt::AlignRight, "cm");

        // width label under the container
        p.drawText(QRectF(body.left(), body.bottom() + 8, w, 20), Qt::AlignHCenter,
                   num(container.innerDiameterCM, 1) + " cm wide");

        // dashed fill line + label
        double lineY = body.bottom() - fillPx;
        p.setPen(QPen(overflow ? QColor(200, 40, 40) : palette().text().color(), 1, Qt::DashLine));
        p.drawLine(QPointF(body.left() - 4, lineY), QPointF(body.right() + 16, lineY));
        QString label = overflow ? "Overflows!\nneeds " + num(fillCM, 1) + " cm"
                                 : num(fillCM, 1) + " cm high\n" +
                                   num(amountML / containerTotalVolML(container) * 100, 0) + "% full";
        p.setPen(overflow ? QColor(200, 40, 40) : palette().text().color());
        p.drawText(QRectF(body.right() + 20, lineY - 18, rightRoom - 24, 40), Qt::AlignLeft | Qt::AlignVCenter, label);
    }

    // drag up/down to tilt the 3D view
    void mousePressEvent(QMouseEvent* e) override{ lastY = e->position().y(); }
    void mouseMoveEvent(QMouseEvent* e) override{
        if(!view3D) return;
        tiltDeg = std::clamp(tiltDeg + (e->position().y() - lastY) * 0.4, 5.0, 85.0);
        lastY = e->position().y();
        update();
    }

    // A cylinder looks the same from every side, so only the tilt matters: seen at angle t, each
    // circle becomes an ellipse rx wide and rx*sin(t) tall, and heights shrink by cos(t).
    // That's a true 3D projection, drawn with plain 2D shapes.
    void paint3D(QPainter& p){
        const double PI = std::acos(-1.0);
        double t = tiltDeg * PI / 180, sinT = std::sin(t), cosT = std::cos(t);
        double D = container.innerDiameterCM, H = container.heightCM;
        const double side = 40, rightRoom = 150, topRoom = 30, bottomRoom = 40;
        double scale = min((width() - side - rightRoom) / D, (height() - topRoom - bottomRoom) / (H * cosT + D * sinT));
        double rx = D * scale / 2, ry = rx * sinT;
        double cx = side + (width() - side - rightRoom) / 2.0;
        double bottomY = topRoom + H * scale * cosT + ry, topY = bottomY - H * scale * cosT;
        auto ellipse = [&](double y){ return QRectF(cx - rx, y - ry, 2 * rx, 2 * ry); };

        double fillCM = fillHeight(container, amountML);
        bool overflow = fillCM > H;
        double fillPx = min(fillCM, H) * scale * cosT;
        if(amountML > 0 && fillPx < 2) fillPx = 2;
        double fillY = bottomY - fillPx;
        QColor text = palette().text().color();
        QColor base = overflow ? QColor(220, 70, 60) : QColor(60, 140, 220);

        // glass body (faint) and the floor seen through it
        QPainterPath glass;
        glass.moveTo(cx - rx, topY);
        glass.lineTo(cx - rx, bottomY);
        glass.arcTo(ellipse(bottomY), 180, 180);
        glass.lineTo(cx + rx, topY);
        glass.arcTo(ellipse(topY), 0, 180);
        glass.closeSubpath();
        p.fillPath(glass, QColor(text.red(), text.green(), text.blue(), 18));
        p.setPen(QPen(QColor(text.red(), text.green(), text.blue(), 70), 1, Qt::DashLine));
        p.drawArc(ellipse(bottomY), 0, 180 * 16);  // back half of the bottom edge

        // liquid column + its surface
        if(amountML > 0){
            QPainterPath liquid;
            liquid.moveTo(cx - rx, fillY);
            liquid.lineTo(cx - rx, bottomY);
            liquid.arcTo(ellipse(bottomY), 180, 180);
            liquid.lineTo(cx + rx, fillY);
            liquid.closeSubpath();
            QLinearGradient grad(cx - rx, 0, cx + rx, 0);
            grad.setColorAt(0, base.lighter(120));
            grad.setColorAt(0.4, base);
            grad.setColorAt(1, base.darker(150));
            p.fillPath(liquid, grad);
            p.setPen(QPen(base.darker(130), 1));
            p.setBrush(base.lighter(140));
            p.drawEllipse(ellipse(fillY));
        }

        // front outline: rim, sides, front half of the bottom
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(text, 2));
        p.drawEllipse(ellipse(topY));
        p.drawLine(QPointF(cx - rx, topY), QPointF(cx - rx, bottomY));
        p.drawLine(QPointF(cx + rx, topY), QPointF(cx + rx, bottomY));
        p.drawArc(ellipse(bottomY), 180 * 16, 180 * 16);

        // labels
        p.setPen(QPen(overflow ? QColor(200, 40, 40) : text, 1, Qt::DashLine));
        p.drawLine(QPointF(cx + rx, fillY), QPointF(cx + rx + 16, fillY));
        QString label = overflow ? "Overflows!\nneeds " + num(fillCM, 1) + " cm"
                                 : num(fillCM, 1) + " cm high\n" + num(amountML / containerTotalVolML(container) * 100, 0) + "% full";
        p.setPen(overflow ? QColor(200, 40, 40) : text);
        p.drawText(QRectF(cx + rx + 20, fillY - 18, rightRoom - 24, 40), Qt::AlignLeft | Qt::AlignVCenter, label);
        p.setPen(text);
        p.drawText(QRectF(cx - 150, bottomY + ry + 6, 300, 20), Qt::AlignHCenter,  // wider than the item so it never clips
                   num(D, 1) + " cm wide x " + num(H, 1) + " cm tall");
        p.drawText(QRectF(8, 6, width() - 16, 20), Qt::AlignLeft, "Drag up/down to tilt");
    }

private:
    Container container{};
    bool hasContainer = false;
    double amountML = 0;
    bool view3D = false;
    double tiltDeg = 25;   // 0 = side view, 90 = looking straight down
    double lastY = 0;
};

// ---------- New item dialog ----------

// `out` holds the starting values. Returns true if the user pressed OK; `save` = keep it in items.txt.
static bool askNewItem(QWidget* parent, Container& out, bool& save){
    QDialog dlg(parent);
    dlg.setWindowTitle("New item");
    auto* name = new QLineEdit(QString::fromStdString(out.name));
    name->setPlaceholderText("e.g. Sport bottle, Big pot");
    auto makeSize = [](double v){
        auto* s = new QDoubleSpinBox;
        s->setRange(0.1, 500);
        s->setDecimals(1);
        s->setSuffix(" cm");
        s->setValue(v);
        return s;
    };
    auto* diameter = makeSize(out.innerDiameterCM);
    auto* height = makeSize(out.heightCM);
    auto* keep = new QCheckBox("Save for later");
    keep->setChecked(true);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

    auto* form = new QFormLayout(&dlg);
    form->addRow("Name:", name);
    form->addRow("Inner diameter:", diameter);
    form->addRow("Inner height:", height);
    form->addRow(keep);
    form->addRow(buttons);

    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, [&]{
        if(name->text().trimmed().isEmpty()){
            QMessageBox::warning(&dlg, "New item", "Please give the item a name.");
            return;
        }
        dlg.accept();
    });

    if(dlg.exec() != QDialog::Accepted) return false;
    out.name = name->text().trimmed().remove('|').toStdString(); // '|' is the file separator
    out.innerDiameterCM = diameter->value();
    out.heightCM = height->value();
    save = keep->isChecked();
    return true;
}

// ---------- Main window ----------

class MainWindow : public QWidget{
public:
    MainWindow(){
        setWindowTitle("Fill Helper");
        resize(900, 560);

        // left: main controls
        auto* title = new QLabel("<b style='font-size:18px'>Fill Helper</b><br>How much goes in your container?");
        auto* photoBtn = new QPushButton("Take a photo");
        auto* newBtn = new QPushButton("Type dimensions...");
        search = new QLineEdit;
        search->setPlaceholderText("Search my items by name");
        search->setClearButtonEnabled(true);
        list = new QListWidget;

        auto* left = new QVBoxLayout;
        left->addWidget(title);
        left->addWidget(photoBtn);
        left->addWidget(newBtn);
        left->addSpacing(8);
        left->addWidget(new QLabel("My items (history):"));
        left->addWidget(search);
        left->addWidget(list, 1);

        // right: amount + results + diagram
        itemLabel = new QLabel;
        ingredient = new QComboBox;
        for(const Ingredient& i : INGREDIENTS) ingredient->addItem(QString::fromStdString(i.name));
        ingredient->addItem("other...");
        density = new QDoubleSpinBox;
        density->setRange(0.01, 25);
        density->setDecimals(2);
        density->setSuffix(" g/mL");
        amount = new QDoubleSpinBox;
        amount->setRange(0, 100000);
        amount->setDecimals(2);
        amount->setValue(5);
        unit = new QComboBox;
        unit->addItems({"g", "ml", "tsp", "tbsp", "cup"});

        auto* amountRow = new QHBoxLayout;
        amountRow->addWidget(amount, 1);
        amountRow->addWidget(unit);

        auto* form = new QFormLayout;
        form->addRow("Ingredient:", ingredient);
        form->addRow("Density:", density);
        form->addRow("Amount:", amountRow);

        results = new QLabel;
        results->setTextInteractionFlags(Qt::TextSelectableByMouse);
        diagram = new DiagramWidget;
        auto* view3D = new QCheckBox("3D view");

        auto* right = new QVBoxLayout;
        right->addWidget(itemLabel);
        right->addLayout(form);
        right->addWidget(results);
        right->addWidget(view3D);
        right->addWidget(diagram, 1);

        auto* root = new QHBoxLayout(this);
        root->addLayout(left, 2);
        root->addLayout(right, 3);

        // wiring
        connect(photoBtn, &QPushButton::clicked, this, [this]{
            Container found{"", 8, 20};
            LookupResult r = photoLookup(this, found);
            if(r == LookupResult::Accepted) addItem(found);   // lets the user check the numbers and save
            else if(r == LookupResult::TypeManually) addItem();
        });
        connect(newBtn, &QPushButton::clicked, this, [this]{ addItem(); });
        connect(search, &QLineEdit::textChanged, this, [this]{ refreshList(); });
        connect(list, &QListWidget::currentRowChanged, this, [this]{ recalc(); });
        list->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(list, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos){ itemMenu(pos); });
        connect(view3D, &QCheckBox::toggled, diagram, &DiagramWidget::setView3D);
        connect(ingredient, &QComboBox::currentIndexChanged, this, [this]{ ingredientChanged(); });
        connect(density, &QDoubleSpinBox::valueChanged, this, [this]{ recalc(); });
        connect(amount, &QDoubleSpinBox::valueChanged, this, [this]{ recalc(); });
        connect(unit, &QComboBox::currentIndexChanged, this, [this]{ recalc(); });

        for(const Container& c : loadItems()) items.push_back(c);
        refreshList();
        ingredient->setCurrentIndex(1); // creatine, the reason this app exists
        ingredientChanged();
    }

private:
    vector<Container> items;   // saved items plus any unsaved ones from this session
    vector<int> shownIndex;    // list row -> index in items
    QLineEdit* search;
    QListWidget* list;
    QLabel* itemLabel;
    QComboBox* ingredient;
    QDoubleSpinBox* density;
    QDoubleSpinBox* amount;
    QComboBox* unit;
    QLabel* results;
    DiagramWidget* diagram;

    void refreshList(){
        string filter = toLower(search->text().toStdString());
        list->clear();
        shownIndex.clear();
        for(int i = 0; i < (int)items.size(); i++){
            const Container& c = items[i];
            if(toLower(c.name).find(filter) == string::npos) continue;
            list->addItem(QString::fromStdString(c.name) + "   (" + num(c.innerDiameterCM, 1) + " x " +
                          num(c.heightCM, 1) + " cm, " + num(containerTotalVolML(c), 0) + " mL)");
            shownIndex.push_back(i);
        }
        if(!shownIndex.empty()) list->setCurrentRow(0);
        recalc();
    }

    void addItem(Container c = {"", 8, 20}){
        bool save = false;
        if(!askNewItem(this, c, save)) return;
        if(save && !saveItem(c))
            QMessageBox::warning(this, "Save", QString::fromStdString("Could not write " + ITEMS_FILE + "."));
        items.push_back(c);
        search->clear();
        refreshList();
        list->setCurrentRow(list->count() - 1);
    }

    // right-click an item: delete it (from the list and from items.txt)
    void itemMenu(const QPoint& pos){
        int row = list->row(list->itemAt(pos));
        if(row < 0 || row >= (int)shownIndex.size()) return;
        QMenu menu;
        QAction* del = menu.addAction("Delete");
        if(menu.exec(list->viewport()->mapToGlobal(pos)) != del) return;
        int idx = shownIndex[row];
        QString name = QString::fromStdString(items[idx].name);
        if(QMessageBox::question(this, "Delete", "Delete \"" + name + "\" from your items? This can't be undone.")
           != QMessageBox::Yes) return;
        deleteSavedItem(items[idx]);  // false just means it was never saved
        items.erase(items.begin() + idx);
        refreshList();
    }

    void ingredientChanged(){
        int i = ingredient->currentIndex();
        bool isOther = i >= (int)INGREDIENTS.size();
        density->setEnabled(isOther);
        if(!isOther) density->setValue(INGREDIENTS[i].density);
        recalc();
    }

    const Container* selected() const{
        int row = list->currentRow();
        return (row >= 0 && row < (int)shownIndex.size()) ? &items[shownIndex[row]] : nullptr;
    }

    void recalc(){
        const Container* c = selected();
        string u = unit->currentText().toStdString();
        double d = density->value();
        double ml = (u == "g") ? gramToMLIngredient(amount->value(), d) : convert(amount->value(), u, "ml");

        itemLabel->setText(c ? "<b>" + QString::fromStdString(c->name).toHtmlEscaped() + "</b> holds " +
                                   num(containerTotalVolML(*c), 0) + " mL"
                             : "<b>No item selected</b>");

        QString what = ingredient->currentText().toHtmlEscaped();
        QString text = "<span style='font-size:20px'><b>" + QString::fromStdString(kitchenAmount(ml)) +
                       "</b></span> of " + what + "<br>" +
                       "<span style='color:gray'>exactly " + num(ml * d) + " g = " + num(ml) + " mL = " +
                       num(convert(ml, "ml", "tsp")) + " tsp = " + num(convert(ml, "ml", "tbsp")) + " tbsp = " +
                       num(convert(ml, "ml", "cup")) + " cup</span>";
        results->setText(text);
        diagram->setData(c, ml);
    }
};

// The AI's reply is parsed by code, so check the parser on canned Ollama replies.
static void photoSelfCheck(){
    auto reply = [](const QString& content){
        return QJsonObject{{"message", QJsonObject{{"role", "assistant"}, {"content", content}}}, {"done", true}};
    };
    QString answer = R"({"found": true, "candidates": [
        {"name": "Shaker 700", "inner_diameter_cm": 9.2, "inner_height_cm": 15, "capacity_ml": 700, "source": "known product"},
        {"name": "", "inner_diameter_cm": 0, "inner_height_cm": 15, "capacity_ml": 0, "source": "junk"},
        {"name": "Shaker 500", "inner_diameter_cm": 8, "inner_height_cm": 12, "capacity_ml": -1, "source": "estimate from photo"},
        {"name": "Shaker 700", "inner_diameter_cm": 9.2, "inner_height_cm": 15, "capacity_ml": 700, "source": "known product"}]})";
    auto c = parseCandidates(reply(answer));
    assert(c.size() == 2);                                   // the junk entry and the repeat are dropped
    assert(c[0].item.name == "Shaker 700" && c[0].item.innerDiameterCM == 9.2 && c[0].capacityML == 700);
    assert(c[1].item.name == "Shaker 500" && c[1].capacityML == 0);
    assert(parseCandidates(reply("```json\n" + answer + "\n```")).size() == 2);  // fenced JSON still works
    assert(parseCandidates(reply("I can't tell.")).empty());
    assert(parseCandidates(QJsonObject{}).empty());
    (void)c;
}

int main(int argc, char** argv){
    runSelfChecks();
    photoSelfCheck();
    QApplication app(argc, argv);
    QDir::setCurrent(QCoreApplication::applicationDirPath()); // items.txt lives next to the exe, however it was started
    MainWindow w;
    w.show();
    return app.exec();
}
