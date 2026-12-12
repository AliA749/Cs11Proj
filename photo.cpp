#include "photo.h"
#include <QWidget>
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QMessageBox>
#include <QAbstractButton>
#include <QFileDialog>
#include <QProgressDialog>
#include <QImage>
#include <QPixmap>
#include <QBuffer>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QCamera>
#include <QMediaDevices>
#include <QMediaCaptureSession>
#include <QImageCapture>
#include <QVideoWidget>
#include <algorithm>

// ---------- Step 1: get a photo ----------

// Camera preview with a "Take photo" button, or pick an image file. Returns a null QImage on cancel.
static QImage getPhoto(QWidget* parent){
    QImage photo;
    auto fromFile = [&]{
        QString path = QFileDialog::getOpenFileName(parent, "Choose a photo of the item", {},
                                                    "Images (*.jpg *.jpeg *.png *.bmp *.webp)");
        if(!path.isEmpty() && !photo.load(path))
            QMessageBox::warning(parent, "Photo", "Could not open that image.");
    };

    if(QMediaDevices::videoInputs().isEmpty()){
        QMessageBox::information(parent, "Take a photo", "No camera found. Choose a photo file instead.");
        fromFile();
        return photo;
    }

    // Windows doesn't ask desktop apps for camera permission, so the app asks itself.
    QMessageBox ask(QMessageBox::Question, "Camera",
                    "Fill Helper wants to turn on your camera to photograph the item. Allow?",
                    QMessageBox::NoButton, parent);
    QAbstractButton* allow = ask.addButton("Allow camera", QMessageBox::AcceptRole);
    QAbstractButton* useFile = ask.addButton("Use a photo file", QMessageBox::ActionRole);
    ask.addButton(QMessageBox::Cancel);
    ask.exec();
    if(ask.clickedButton() == useFile){ fromFile(); return photo; }
    if(ask.clickedButton() != allow) return photo;

    QDialog dlg(parent);
    dlg.setWindowTitle("Take a photo");
    dlg.resize(640, 560);
    auto* video = new QVideoWidget;
    auto* status = new QLabel("Hold the item so the whole thing is in view, label facing the camera.");
    status->setWordWrap(true);
    auto* take = new QPushButton("Take photo");
    take->setDefault(true);
    auto* file = new QPushButton("Choose file instead...");
    auto* cancel = new QPushButton("Cancel");
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(file);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(take);
    auto* layout = new QVBoxLayout(&dlg);
    layout->addWidget(video, 1);
    layout->addWidget(status);
    layout->addLayout(buttons);

    QCamera camera(QMediaDevices::defaultVideoInput());
    QImageCapture capture;
    QMediaCaptureSession session;
    session.setCamera(&camera);
    session.setImageCapture(&capture);
    session.setVideoOutput(video);

    QObject::connect(&camera, &QCamera::errorOccurred, &dlg, [&](QCamera::Error, const QString& msg){
        status->setText("Camera problem: " + msg + "\nIf the camera is blocked, open Windows Settings > Privacy & security > "
                        "Camera and turn on \"Let desktop apps access your camera\", or choose a file instead.");
        take->setEnabled(false);
    });
    QObject::connect(&capture, &QImageCapture::imageCaptured, &dlg, [&](int, const QImage& img){
        photo = img;
        dlg.accept();
    });
    QObject::connect(take, &QPushButton::clicked, &dlg, [&]{
        if(capture.isReadyForCapture()) capture.capture();
        else status->setText("Camera is still starting, try again in a second.");
    });
    QObject::connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    bool wantFile = false;
    QObject::connect(file, &QPushButton::clicked, &dlg, [&]{ wantFile = true; dlg.reject(); });

    camera.start();
    dlg.exec();
    camera.stop();
    if(wantFile) fromFile();
    return photo;
}

// ---------- Step 2: ask the local AI (Ollama) ----------

// Any Ollama model with "vision" in `ollama show <model>` works. Override with the FILLHELPER_MODEL env var.
static QString modelName(){
    QString m = qEnvironmentVariable("FILLHELPER_MODEL");
    return m.isEmpty() ? "qwen3-vl:8b-instruct" : m;
}

static const char* PROMPT =
    "This photo shows a container someone wants to measure ingredients into: a bottle, shaker, cup, jar, pot or pan.\n"
    "1. Identify the product if you can (brand, model, size). Use what you know about that product's published "
    "capacity and dimensions; if you don't know it, estimate from the photo (labels, logos, proportions).\n"
    "2. Treat the inside as a cylinder. Give the INNER diameter and the usable inner height in cm. If you only know "
    "the capacity and height, work out the diameter as 2*sqrt(capacity_ml / (pi * height_cm)).\n"
    "3. \"found\" is true only if you recognised the specific product. Put your best match first and list up to 4 "
    "plausible matches (other sizes or models). \"source\" says how you know: \"known product\" or \"estimate from photo\".";

// The answer must match this JSON schema; Ollama enforces it ("structured outputs").
static QJsonObject answerSchema(){
    QJsonObject num{{"type", "number"}}, str{{"type", "string"}};
    QJsonObject candidate{
        {"type", "object"},
        {"properties", QJsonObject{{"name", str}, {"inner_diameter_cm", num}, {"inner_height_cm", num},
                                   {"capacity_ml", num}, {"source", str}}},
        {"required", QJsonArray{"name", "inner_diameter_cm", "inner_height_cm", "capacity_ml", "source"}},
    };
    return QJsonObject{
        {"type", "object"},
        {"properties", QJsonObject{{"found", QJsonObject{{"type", "boolean"}}},
                                   {"candidates", QJsonObject{{"type", "array"}, {"items", candidate}}}}},
        {"required", QJsonArray{"found", "candidates"}},
    };
}

// shortcut: blocks inside a local event loop (the window still repaints); fine for one request at a time
static QJsonObject postChat(const QJsonObject& body, QProgressDialog& progress, QString& error){
    QNetworkRequest req(QUrl("http://localhost:11434/api/chat"));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setTransferTimeout(300000); // the first request also loads the model into memory

    static QNetworkAccessManager net;
    QNetworkReply* reply = net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
    loop.exec();

    QByteArray data = reply->readAll();
    int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QNetworkReply::NetworkError netErr = reply->error();
    QString netMsg = reply->errorString();
    reply->deleteLater();

    if(netErr == QNetworkReply::OperationCanceledError){ error = "cancelled"; return {}; }
    if(netErr == QNetworkReply::ConnectionRefusedError){
        error = "Ollama isn't running. Start the Ollama app (or run  ollama serve ) and try again.";
        return {};
    }
    QJsonObject json = QJsonDocument::fromJson(data).object();
    if(status != 200){
        QString msg = json["error"].toString();
        if(msg.contains("not found")) msg += "\n\nDownload it with:  ollama pull " + modelName();
        error = "The AI request failed (" + (status ? "HTTP " + QString::number(status) : netMsg) + ")" +
                (msg.isEmpty() ? "." : ":\n" + msg);
        return {};
    }
    return json;
}

std::vector<Candidate> parseCandidates(const QJsonObject& response){
    QString text = response["message"].toObject()["content"].toString();

    // structured output is plain JSON; if a model wraps it in ```json fences anyway, take what's inside
    int fence = text.indexOf("```");
    if(fence >= 0){
        int start = text.indexOf('\n', fence) + 1, end = text.indexOf("```", start);
        text = text.mid(start, end < 0 ? -1 : end - start);
    }

    std::vector<Candidate> out;
    // model output is untrusted: keep only well-formed, sensible entries
    for(const QJsonValue& v : QJsonDocument::fromJson(text.toUtf8()).object()["candidates"].toArray()){
        QJsonObject o = v.toObject();
        Candidate c;
        c.item.name = o["name"].toString().trimmed().remove('|').left(100).toStdString();
        c.item.innerDiameterCM = o["inner_diameter_cm"].toDouble();
        c.item.heightCM = o["inner_height_cm"].toDouble();
        c.capacityML = std::max(0.0, o["capacity_ml"].toDouble());
        c.source = o["source"].toString().left(300);
        bool sane = !c.item.name.empty() && c.item.innerDiameterCM > 0 && c.item.innerDiameterCM <= 500 &&
                    c.item.heightCM > 0 && c.item.heightCM <= 500;
        // small models sometimes repeat the same match
        bool repeat = std::any_of(out.begin(), out.end(), [&](const Candidate& o){
            return o.item.name == c.item.name && o.item.innerDiameterCM == c.item.innerDiameterCM &&
                   o.item.heightCM == c.item.heightCM;
        });
        if(sane && !repeat) out.push_back(c);
        if(out.size() == 4) break;
    }
    return out;
}

// One lookup. `hint` is extra text from the user ("it's the 32 oz one"). Empty result + empty error = nothing found.
static std::vector<Candidate> askAI(QWidget* parent, const QImage& photo, const QString& hint, QString& error){
    // small vision models don't gain from huge photos, and smaller is faster
    QImage small = photo.width() > 1024 || photo.height() > 1024
                 ? photo.scaled(1024, 1024, Qt::KeepAspectRatio, Qt::SmoothTransformation) : photo;
    QByteArray jpg;
    QBuffer buf(&jpg);
    buf.open(QIODevice::WriteOnly);
    small.convertToFormat(QImage::Format_RGB888).save(&buf, "JPEG", 85);

    QString prompt = PROMPT;
    if(!hint.trimmed().isEmpty()) prompt += "\nThe user adds: " + hint.trimmed();

    QJsonObject body{
        {"model", modelName()},
        {"stream", false},
        {"think", false},                                  // skip slow step-by-step reasoning
        {"format", answerSchema()},
        {"options", QJsonObject{{"temperature", 0.2}}},    // steadier answers
        {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", prompt},
                                            {"images", QJsonArray{QString::fromLatin1(jpg.toBase64())}}}}},
    };

    QProgressDialog progress("Asking the AI on this computer what this is...\n"
                             "The first lookup can take a minute while the model loads.", "Cancel", 0, 0, parent);
    progress.setWindowTitle("Looking it up");
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.show();

    QJsonObject response = postChat(body, progress, error);
    if(!error.isEmpty()) return {};
    return parseCandidates(response);
}

// ---------- Step 3: user confirms ----------

LookupResult photoLookup(QWidget* parent, Container& out){
    QImage photo = getPhoto(parent);
    if(photo.isNull()) return LookupResult::Cancelled;

    QString hint;
    while(true){
        QString error;
        std::vector<Candidate> found = askAI(parent, photo, hint, error);
        if(error == "cancelled") return LookupResult::Cancelled;
        if(!error.isEmpty()){
            QMessageBox::warning(parent, "Photo lookup", error + "\n\nYou can type the dimensions instead.");
            return LookupResult::TypeManually;
        }

        QDialog dlg(parent);
        dlg.setWindowTitle("Is this your item?");
        dlg.resize(620, 460);
        auto* pic = new QLabel;
        pic->setPixmap(QPixmap::fromImage(photo.scaled(220, 300, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        pic->setAlignment(Qt::AlignTop);
        auto* heading = new QLabel(found.empty() ? "<b>No match found.</b> Add a hint and search again, "
                                                   "or type the dimensions yourself."
                                                 : "<b>We think it's one of these.</b> Pick yours:");
        heading->setWordWrap(true);
        auto* list = new QListWidget;
        for(const Candidate& c : found){
            QString line = QString::fromStdString(c.item.name) + "\n   " +
                           QString::number(c.item.innerDiameterCM, 'f', 1) + " cm wide x " +
                           QString::number(c.item.heightCM, 'f', 1) + " cm tall" +
                           (c.capacityML > 0 ? ", " + QString::number(c.capacityML, 'f', 0) + " mL" : "") +
                           "\n   (" + c.source + ")";
            list->addItem(line);
        }
        if(!found.empty()) list->setCurrentRow(0);
        auto* hintEdit = new QLineEdit(hint);
        hintEdit->setPlaceholderText("Hint for another try, e.g. \"Owala FreeSip 32 oz\"");
        auto* use = new QPushButton("Yes, use this");
        use->setEnabled(!found.empty());
        use->setDefault(true);
        auto* again = new QPushButton("Search again");
        auto* manual = new QPushButton("Type it myself");

        auto* right = new QVBoxLayout;
        right->addWidget(heading);
        right->addWidget(list, 1);
        right->addWidget(hintEdit);
        auto* top = new QHBoxLayout;
        top->addWidget(pic);
        top->addLayout(right, 1);
        auto* buttons = new QHBoxLayout;
        buttons->addWidget(manual);
        buttons->addStretch();
        buttons->addWidget(again);
        buttons->addWidget(use);
        auto* layout = new QVBoxLayout(&dlg);
        layout->addLayout(top, 1);
        layout->addLayout(buttons);

        enum { USE = 1, AGAIN = 2, MANUAL = 3 };
        QObject::connect(use, &QPushButton::clicked, &dlg, [&]{ dlg.done(USE); });
        QObject::connect(again, &QPushButton::clicked, &dlg, [&]{ dlg.done(AGAIN); });
        QObject::connect(manual, &QPushButton::clicked, &dlg, [&]{ dlg.done(MANUAL); });
        QObject::connect(list, &QListWidget::itemDoubleClicked, &dlg, [&]{ dlg.done(USE); });

        int result = dlg.exec();
        if(result == USE && list->currentRow() >= 0){
            out = found[list->currentRow()].item;
            return LookupResult::Accepted;
        }
        if(result == MANUAL) return LookupResult::TypeManually;
        if(result != AGAIN) return LookupResult::Cancelled;  // window closed
        hint = hintEdit->text();
    }
}
