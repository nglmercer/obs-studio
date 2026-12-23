#pragma once

#include <utility/MultistreamOutputManager.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <optional>

namespace multistream_dock_detail {

inline QString Utf8(const std::string &text)
{
	return QString::fromUtf8(text.c_str());
}

inline void PopulateVideoEncoderCombo(QComboBox *combo, const std::string &currentId)
{
	size_t index = 0;
	const char *encoderId = nullptr;
	while (obs_enum_encoder_types(index++, &encoderId)) {
		if (!encoderId || obs_get_encoder_type(encoderId) != OBS_ENCODER_VIDEO) {
			continue;
		}
		const uint32_t caps = obs_get_encoder_caps(encoderId);
		if ((caps & (OBS_ENCODER_CAP_DEPRECATED | OBS_ENCODER_CAP_INTERNAL)) != 0) {
			continue;
		}
		const char *displayName = obs_encoder_get_display_name(encoderId);
		const QString id = QString::fromUtf8(encoderId);
		const QString label = displayName && *displayName
					      ? QStringLiteral("%1 (%2)").arg(QString::fromUtf8(displayName), id)
					      : id;
		combo->addItem(label, id);
	}

	const QString current = QString::fromUtf8(currentId.c_str());
	int found = combo->findData(current);
	if (found < 0 && !current.isEmpty()) {
		combo->addItem(current, current);
		found = combo->count() - 1;
	}
	if (found >= 0) {
		combo->setCurrentIndex(found);
	} else {
		const int x264 = combo->findData(QStringLiteral("obs_x264"));
		combo->setCurrentIndex(x264 >= 0 ? x264 : 0);
	}
}

class DestinationDialog : public QDialog {
	MultistreamDestinationConfig result;

	QLineEdit *nameEdit = nullptr;
	QLineEdit *serverEdit = nullptr;
	QLineEdit *keyEdit = nullptr;
	QCheckBox *enabledCheck = nullptr;
	QCheckBox *linkedCheck = nullptr;
	QComboBox *encoderModeCombo = nullptr;
	QComboBox *encoderCombo = nullptr;
	QSpinBox *bitrateSpin = nullptr;
	QSpinBox *audioBitrateSpin = nullptr;
	QSpinBox *audioTrackSpin = nullptr;
	QCheckBox *customResolutionCheck = nullptr;
	QSpinBox *widthSpin = nullptr;
	QSpinBox *heightSpin = nullptr;
	QSpinBox *fpsDivisorSpin = nullptr;
	QComboBox *scaleFilterCombo = nullptr;
	QComboBox *delayModeCombo = nullptr;
	QSpinBox *delaySecSpin = nullptr;
	QComboBox *reconnectModeCombo = nullptr;
	QSpinBox *maxRetriesSpin = nullptr;
	QSpinBox *retryDelaySpin = nullptr;

	static int ModeIndex(int value, int fallback = 0) { return value >= 0 ? value : fallback; }

	void UpdateEncoderState()
	{
		const bool independent = encoderModeCombo->currentData().toInt() ==
					 static_cast<int>(MultistreamEncoderMode::Independent);
		for (QWidget *widget :
		     {static_cast<QWidget *>(encoderCombo), static_cast<QWidget *>(bitrateSpin),
		      static_cast<QWidget *>(audioBitrateSpin), static_cast<QWidget *>(customResolutionCheck),
		      static_cast<QWidget *>(widthSpin), static_cast<QWidget *>(heightSpin),
		      static_cast<QWidget *>(fpsDivisorSpin), static_cast<QWidget *>(scaleFilterCombo)}) {
			widget->setEnabled(independent);
		}
		const bool customResolution = independent && customResolutionCheck->isChecked();
		widthSpin->setEnabled(customResolution);
		heightSpin->setEnabled(customResolution);
	}

	void UpdateDelayState()
	{
		delaySecSpin->setEnabled(delayModeCombo->currentData().toInt() ==
					 static_cast<int>(MultistreamDelayMode::Custom));
	}

	void UpdateReconnectState()
	{
		const bool custom = reconnectModeCombo->currentData().toInt() ==
				    static_cast<int>(MultistreamReconnectMode::Custom);
		maxRetriesSpin->setEnabled(custom);
		retryDelaySpin->setEnabled(custom);
	}

	MultistreamDestinationConfig BuildConfig() const
	{
		MultistreamDestinationConfig cfg = result;
		cfg.name = nameEdit->text().trimmed().toStdString();
		cfg.serverUrl = serverEdit->text().trimmed().toStdString();
		cfg.streamKey = keyEdit->text().toStdString();
		cfg.enabled = enabledCheck->isChecked();
		cfg.startWithMainStream = linkedCheck->isChecked();
		cfg.encoderMode = static_cast<MultistreamEncoderMode>(encoderModeCombo->currentData().toInt());
		cfg.encoderId = encoderCombo->currentData().toString().toStdString();
		cfg.bitrateKbps = static_cast<uint32_t>(bitrateSpin->value());
		cfg.audioBitrateKbps = static_cast<uint32_t>(audioBitrateSpin->value());
		cfg.audioTrack = static_cast<uint32_t>(audioTrackSpin->value());
		if (customResolutionCheck->isChecked()) {
			cfg.width = static_cast<uint32_t>(widthSpin->value());
			cfg.height = static_cast<uint32_t>(heightSpin->value());
		} else {
			cfg.width = 0;
			cfg.height = 0;
		}
		cfg.fpsDenominator = static_cast<uint32_t>(fpsDivisorSpin->value());
		cfg.scaleFilter = static_cast<MultistreamScaleFilter>(scaleFilterCombo->currentData().toInt());
		cfg.delayMode = static_cast<MultistreamDelayMode>(delayModeCombo->currentData().toInt());
		cfg.delaySec = static_cast<uint32_t>(delaySecSpin->value());
		cfg.reconnectMode = static_cast<MultistreamReconnectMode>(reconnectModeCombo->currentData().toInt());
		cfg.maxRetries = static_cast<uint32_t>(maxRetriesSpin->value());
		cfg.retryDelaySec = static_cast<uint32_t>(retryDelaySpin->value());
		return cfg;
	}

public:
	explicit DestinationDialog(QWidget *parent, const MultistreamDestinationConfig &initial)
		: QDialog(parent),
		  result(initial)
	{
		setWindowTitle(QTStr("Basic.Multistream.EditTitle"));
		setModal(true);
		resize(560, 640);

		auto *root = new QVBoxLayout(this);
		auto *form = new QFormLayout();
		root->addLayout(form);

		nameEdit = new QLineEdit(Utf8(initial.name), this);
		serverEdit = new QLineEdit(Utf8(initial.serverUrl), this);
		serverEdit->setPlaceholderText(QStringLiteral("rtmp://server.example/live"));
		keyEdit = new QLineEdit(Utf8(initial.streamKey), this);
		keyEdit->setEchoMode(QLineEdit::PasswordEchoOnEdit);
		form->addRow(QTStr("Basic.Multistream.Name"), nameEdit);
		form->addRow(QTStr("Basic.Multistream.ServerUrl"), serverEdit);
		form->addRow(QTStr("Basic.Multistream.StreamKey"), keyEdit);

		auto *securityNote = new QLabel(QTStr("Basic.Multistream.KeyStorageWarning"), this);
		securityNote->setWordWrap(true);
		form->addRow(QString(), securityNote);

		enabledCheck = new QCheckBox(QTStr("Basic.Multistream.Enabled"), this);
		enabledCheck->setChecked(initial.enabled);
		linkedCheck = new QCheckBox(QTStr("Basic.Multistream.StartWithMain"), this);
		linkedCheck->setChecked(initial.startWithMainStream);
		form->addRow(QString(), enabledCheck);
		form->addRow(QString(), linkedCheck);

		encoderModeCombo = new QComboBox(this);
		encoderModeCombo->addItem(QTStr("Basic.Multistream.EncoderIndependent"),
					  static_cast<int>(MultistreamEncoderMode::Independent));
		encoderModeCombo->addItem(QTStr("Basic.Multistream.EncoderSharedMain"),
					  static_cast<int>(MultistreamEncoderMode::SharedMainStream));
		encoderModeCombo->setCurrentIndex(
			ModeIndex(encoderModeCombo->findData(static_cast<int>(initial.encoderMode))));
		form->addRow(QTStr("Basic.Multistream.EncoderMode"), encoderModeCombo);

		encoderCombo = new QComboBox(this);
		PopulateVideoEncoderCombo(encoderCombo, initial.encoderId);
		form->addRow(QTStr("Basic.Multistream.VideoEncoder"), encoderCombo);

		bitrateSpin = new QSpinBox(this);
		bitrateSpin->setRange(100, 200000);
		bitrateSpin->setSuffix(QStringLiteral(" kbps"));
		bitrateSpin->setValue(static_cast<int>(initial.bitrateKbps));
		form->addRow(QTStr("Basic.Multistream.VideoBitrate"), bitrateSpin);

		audioBitrateSpin = new QSpinBox(this);
		audioBitrateSpin->setRange(32, 1024);
		audioBitrateSpin->setSuffix(QStringLiteral(" kbps"));
		audioBitrateSpin->setValue(static_cast<int>(initial.audioBitrateKbps));
		form->addRow(QTStr("Basic.Multistream.AudioBitrate"), audioBitrateSpin);

		audioTrackSpin = new QSpinBox(this);
		audioTrackSpin->setRange(1, static_cast<int>(MultistreamMaxAudioTracks));
		audioTrackSpin->setValue(static_cast<int>(initial.audioTrack));
		form->addRow(QTStr("Basic.Multistream.AudioTrack"), audioTrackSpin);

		customResolutionCheck = new QCheckBox(QTStr("Basic.Multistream.CustomResolution"), this);
		customResolutionCheck->setChecked(initial.width != 0 && initial.height != 0);
		form->addRow(QString(), customResolutionCheck);

		widthSpin = new QSpinBox(this);
		widthSpin->setRange(16, static_cast<int>(MultistreamMaxDimension));
		widthSpin->setSingleStep(2);
		widthSpin->setValue(static_cast<int>(initial.width ? initial.width : 1280));
		form->addRow(QTStr("Basic.Multistream.Width"), widthSpin);

		heightSpin = new QSpinBox(this);
		heightSpin->setRange(16, static_cast<int>(MultistreamMaxDimension));
		heightSpin->setSingleStep(2);
		heightSpin->setValue(static_cast<int>(initial.height ? initial.height : 720));
		form->addRow(QTStr("Basic.Multistream.Height"), heightSpin);

		fpsDivisorSpin = new QSpinBox(this);
		fpsDivisorSpin->setRange(1, static_cast<int>(MultistreamMaxFpsDenominator));
		fpsDivisorSpin->setValue(static_cast<int>(initial.fpsDenominator));
		form->addRow(QTStr("Basic.Multistream.FpsDivisor"), fpsDivisorSpin);

		scaleFilterCombo = new QComboBox(this);
		scaleFilterCombo->addItem(QTStr("ScaleFiltering.Bilinear"),
					  static_cast<int>(MultistreamScaleFilter::Bilinear));
		scaleFilterCombo->addItem(QTStr("ScaleFiltering.Bicubic"),
					  static_cast<int>(MultistreamScaleFilter::Bicubic));
		scaleFilterCombo->addItem(QTStr("ScaleFiltering.Lanczos"),
					  static_cast<int>(MultistreamScaleFilter::Lanczos));
		scaleFilterCombo->addItem(QTStr("ScaleFiltering.Area"), static_cast<int>(MultistreamScaleFilter::Area));
		scaleFilterCombo->setCurrentIndex(
			ModeIndex(scaleFilterCombo->findData(static_cast<int>(initial.scaleFilter)), 1));
		form->addRow(QTStr("Basic.Multistream.ScaleFilter"), scaleFilterCombo);

		delayModeCombo = new QComboBox(this);
		delayModeCombo->addItem(QTStr("Basic.Multistream.DelayInherit"),
					static_cast<int>(MultistreamDelayMode::InheritObs));
		delayModeCombo->addItem(QTStr("Basic.Multistream.DelayDisabled"),
					static_cast<int>(MultistreamDelayMode::Disabled));
		delayModeCombo->addItem(QTStr("Basic.Multistream.DelayCustom"),
					static_cast<int>(MultistreamDelayMode::Custom));
		delayModeCombo->setCurrentIndex(
			ModeIndex(delayModeCombo->findData(static_cast<int>(initial.delayMode))));
		form->addRow(QTStr("Basic.Multistream.DelayMode"), delayModeCombo);

		delaySecSpin = new QSpinBox(this);
		delaySecSpin->setRange(1, static_cast<int>(MultistreamMaxDelaySec));
		delaySecSpin->setSuffix(QStringLiteral(" s"));
		delaySecSpin->setValue(static_cast<int>(initial.delaySec ? initial.delaySec : 30));
		form->addRow(QTStr("Basic.Multistream.DelaySeconds"), delaySecSpin);

		reconnectModeCombo = new QComboBox(this);
		reconnectModeCombo->addItem(QTStr("Basic.Multistream.ReconnectInherit"),
					    static_cast<int>(MultistreamReconnectMode::InheritObs));
		reconnectModeCombo->addItem(QTStr("Basic.Multistream.ReconnectDisabled"),
					    static_cast<int>(MultistreamReconnectMode::Disabled));
		reconnectModeCombo->addItem(QTStr("Basic.Multistream.ReconnectCustom"),
					    static_cast<int>(MultistreamReconnectMode::Custom));
		reconnectModeCombo->setCurrentIndex(
			ModeIndex(reconnectModeCombo->findData(static_cast<int>(initial.reconnectMode))));
		form->addRow(QTStr("Basic.Multistream.ReconnectMode"), reconnectModeCombo);

		maxRetriesSpin = new QSpinBox(this);
		maxRetriesSpin->setRange(1, 100);
		maxRetriesSpin->setValue(static_cast<int>(initial.maxRetries));
		form->addRow(QTStr("Basic.Multistream.MaxRetries"), maxRetriesSpin);

		retryDelaySpin = new QSpinBox(this);
		retryDelaySpin->setRange(1, 60);
		retryDelaySpin->setSuffix(QStringLiteral(" s"));
		retryDelaySpin->setValue(static_cast<int>(initial.retryDelaySec));
		form->addRow(QTStr("Basic.Multistream.RetryDelay"), retryDelaySpin);

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
		root->addWidget(buttons);

		connect(encoderModeCombo, &QComboBox::currentIndexChanged, this, [this](int) { UpdateEncoderState(); });
		connect(customResolutionCheck, &QCheckBox::toggled, this, [this](bool) { UpdateEncoderState(); });
		connect(delayModeCombo, &QComboBox::currentIndexChanged, this, [this](int) { UpdateDelayState(); });
		connect(reconnectModeCombo, &QComboBox::currentIndexChanged, this,
			[this](int) { UpdateReconnectState(); });
		connect(buttons, &QDialogButtonBox::rejected, this, [this] { reject(); });
		connect(buttons, &QDialogButtonBox::accepted, this, [this] {
			const MultistreamDestinationConfig candidate = BuildConfig();
			MultistreamDestinationConfig validationCandidate = candidate;
			if (validationCandidate.id.empty()) {
				validationCandidate.id = "new-destination";
			}
			const std::vector<std::string> errors = ValidateMultistreamDestination(validationCandidate);
			if (!errors.empty()) {
				QString text;
				for (const std::string &error : errors) {
					if (!text.isEmpty()) {
						text += QStringLiteral("\n");
					}
					text += Utf8(error);
				}
				QMessageBox::warning(this, QTStr("Basic.Multistream.InvalidTitle"), text);
				return;
			}
			result = candidate;
			accept();
		});

		UpdateEncoderState();
		UpdateDelayState();
		UpdateReconnectState();
	}

	const MultistreamDestinationConfig &Result() const noexcept { return result; }
};

inline bool EditDestination(QWidget *parent, MultistreamDestinationConfig &config)
{
	DestinationDialog dialog(parent, config);
	if (dialog.exec() != QDialog::Accepted) {
		return false;
	}
	config = dialog.Result();
	return true;
}

inline QString StatusText(const MultistreamDestinationStatus &status)
{
	if (!status.config.enabled) {
		return QTStr("Basic.Multistream.StatusDisabled");
	}
	if (status.startRequested) {
		return QTStr("Basic.Multistream.StatusStarting");
	}
	if (status.active && status.reconnecting) {
		return QTStr("Basic.Stats.Status.Reconnecting");
	}
	if (status.active) {
		return QTStr("Basic.Stats.Status.Live");
	}
	return QTStr("Basic.Stats.Status.Inactive");
}

inline QString EncoderText(const MultistreamDestinationConfig &cfg)
{
	if (cfg.encoderMode == MultistreamEncoderMode::SharedMainStream) {
		return QTStr("Basic.Multistream.EncoderSharedMainShort");
	}
	QString text = Utf8(cfg.encoderId);
	if (cfg.width && cfg.height) {
		text += QStringLiteral(" %1x%2").arg(cfg.width).arg(cfg.height);
	}
	if (cfg.fpsDenominator > 1) {
		text += QStringLiteral(" /%1 fps").arg(cfg.fpsDenominator);
	}
	return text;
}

} // namespace multistream_dock_detail

class MultistreamDockWidget : public QWidget {
	MultistreamOutputManager *manager = nullptr;
	QTreeWidget *tree = nullptr;
	QPushButton *addButton = nullptr;
	QPushButton *editButton = nullptr;
	QPushButton *removeButton = nullptr;
	QPushButton *startButton = nullptr;
	QPushButton *stopButton = nullptr;
	QPushButton *startAllButton = nullptr;
	QPushButton *stopAllButton = nullptr;
	QTimer refreshTimer;
	bool updatingTree = false;

	QString SelectedId() const
	{
		QTreeWidgetItem *item = tree->currentItem();
		return item ? item->data(0, Qt::UserRole).toString() : QString();
	}

	void ShowError(const QString &error)
	{
		QMessageBox::warning(this, QTStr("Basic.Multistream.ErrorTitle"), error);
	}

	void AddDestination()
	{
		MultistreamDestinationConfig cfg;
		cfg.name = QTStr("Basic.Multistream.DefaultName").arg(tree->topLevelItemCount() + 1).toStdString();
		if (!multistream_dock_detail::EditDestination(this, cfg)) {
			return;
		}
		std::string error;
		if (!manager->AddDestination(cfg, &error)) {
			ShowError(multistream_dock_detail::Utf8(error));
		}
		Refresh();
	}

	void EditSelected()
	{
		const QString id = SelectedId();
		for (const MultistreamDestinationConfig &existing : manager->Destinations()) {
			if (QString::fromUtf8(existing.id.c_str()) != id) {
				continue;
			}
			MultistreamDestinationConfig cfg = existing;
			if (!multistream_dock_detail::EditDestination(this, cfg)) {
				return;
			}
			std::string error;
			if (!manager->UpdateDestination(cfg, &error)) {
				ShowError(multistream_dock_detail::Utf8(error));
			}
			Refresh();
			return;
		}
	}

	void RemoveSelected()
	{
		const QString id = SelectedId();
		if (id.isEmpty()) {
			return;
		}
		if (QMessageBox::question(this, QTStr("Basic.Multistream.RemoveTitle"),
					  QTStr("Basic.Multistream.RemoveConfirm")) != QMessageBox::Yes) {
			return;
		}
		std::string error;
		if (!manager->RemoveDestination(id.toStdString(), &error)) {
			ShowError(multistream_dock_detail::Utf8(error));
		}
		Refresh();
	}

	void StartSelected()
	{
		const QString id = SelectedId();
		if (id.isEmpty()) {
			return;
		}
		std::string error;
		if (!manager->StartDestination(id.toStdString(), &error, false)) {
			ShowError(multistream_dock_detail::Utf8(error));
		}
		Refresh();
	}

	void StopSelected()
	{
		const QString id = SelectedId();
		if (!id.isEmpty()) {
			manager->StopDestination(id.toStdString(), false);
		}
		Refresh();
	}

	void StartAll()
	{
		std::vector<std::string> errors;
		manager->StartEnabledDestinations(&errors, false);
		if (!errors.empty()) {
			QString text;
			for (const std::string &error : errors) {
				text += multistream_dock_detail::Utf8(error) + QStringLiteral("\n");
			}
			ShowError(text.trimmed());
		}
		Refresh();
	}

	void StopAll()
	{
		manager->StopAll(false);
		Refresh();
	}

	void UpdateButtonState()
	{
		const QString id = SelectedId();
		bool enabled = false;
		bool active = false;
		bool starting = false;
		if (!id.isEmpty()) {
			for (const MultistreamDestinationStatus &status : manager->StatusSnapshot()) {
				if (QString::fromUtf8(status.config.id.c_str()) == id) {
					enabled = status.config.enabled;
					active = status.active;
					starting = status.startRequested;
					break;
				}
			}
		}
		editButton->setEnabled(!id.isEmpty() && !active && !starting);
		removeButton->setEnabled(!id.isEmpty() && !active && !starting);
		startButton->setEnabled(!id.isEmpty() && enabled && !active && !starting);
		stopButton->setEnabled(!id.isEmpty() && (active || starting));
		startAllButton->setEnabled(!manager->Destinations().empty());
		stopAllButton->setEnabled(manager->AnyActive());
	}

public:
	explicit MultistreamDockWidget(MultistreamOutputManager *manager_, QWidget *parent = nullptr)
		: QWidget(parent),
		  manager(manager_)
	{
		auto *layout = new QVBoxLayout(this);
		tree = new QTreeWidget(this);
		tree->setColumnCount(5);
		tree->setHeaderLabels(
			{QTStr("Basic.Multistream.ColumnDestination"), QTStr("Basic.Multistream.ColumnStatus"),
			 QTStr("Basic.Multistream.ColumnEncoder"), QTStr("Basic.Multistream.ColumnOutput"),
			 QTStr("Basic.Multistream.ColumnError")});
		tree->setRootIsDecorated(false);
		tree->setUniformRowHeights(true);
		tree->setSelectionMode(QAbstractItemView::SingleSelection);
		tree->setSelectionBehavior(QAbstractItemView::SelectRows);
		layout->addWidget(tree);

		auto *rowButtons = new QHBoxLayout();
		addButton = new QPushButton(QTStr("Add"), this);
		editButton = new QPushButton(QTStr("Basic.Multistream.Edit"), this);
		removeButton = new QPushButton(QTStr("Remove"), this);
		rowButtons->addWidget(addButton);
		rowButtons->addWidget(editButton);
		rowButtons->addWidget(removeButton);
		rowButtons->addStretch();
		layout->addLayout(rowButtons);

		auto *streamButtons = new QHBoxLayout();
		startButton = new QPushButton(QTStr("Basic.Multistream.Start"), this);
		stopButton = new QPushButton(QTStr("Basic.Multistream.Stop"), this);
		startAllButton = new QPushButton(QTStr("Basic.Multistream.StartAll"), this);
		stopAllButton = new QPushButton(QTStr("Basic.Multistream.StopAll"), this);
		streamButtons->addWidget(startButton);
		streamButtons->addWidget(stopButton);
		streamButtons->addStretch();
		streamButtons->addWidget(startAllButton);
		streamButtons->addWidget(stopAllButton);
		layout->addLayout(streamButtons);

		connect(addButton, &QPushButton::clicked, this, [this] { AddDestination(); });
		connect(editButton, &QPushButton::clicked, this, [this] { EditSelected(); });
		connect(removeButton, &QPushButton::clicked, this, [this] { RemoveSelected(); });
		connect(startButton, &QPushButton::clicked, this, [this] { StartSelected(); });
		connect(stopButton, &QPushButton::clicked, this, [this] { StopSelected(); });
		connect(startAllButton, &QPushButton::clicked, this, [this] { StartAll(); });
		connect(stopAllButton, &QPushButton::clicked, this, [this] { StopAll(); });
		connect(tree, &QTreeWidget::itemSelectionChanged, this, [this] { UpdateButtonState(); });
		connect(tree, &QTreeWidget::itemDoubleClicked, this,
			[this](QTreeWidgetItem *, int) { EditSelected(); });
		connect(&refreshTimer, &QTimer::timeout, this, [this] { Refresh(); });
		refreshTimer.start(1000);

		Refresh();
	}

	void Refresh()
	{
		if (updatingTree) {
			return;
		}
		updatingTree = true;
		const QString selected = SelectedId();
		tree->clear();
		int selectRow = -1;
		int row = 0;
		for (const MultistreamDestinationStatus &status : manager->StatusSnapshot()) {
			const QString id = QString::fromUtf8(status.config.id.c_str());
			auto *item = new QTreeWidgetItem(tree);
			item->setText(0, multistream_dock_detail::Utf8(status.config.name));
			item->setText(1, multistream_dock_detail::StatusText(status));
			item->setText(2, multistream_dock_detail::EncoderText(status.config));
			item->setText(3, multistream_dock_detail::Utf8(status.config.serverUrl));
			item->setText(4, multistream_dock_detail::Utf8(status.lastError));
			item->setData(0, Qt::UserRole, id);
			item->setToolTip(
				0, QStringLiteral("%1\n%2").arg(id, multistream_dock_detail::Utf8(status.outputName)));
			item->setToolTip(3, multistream_dock_detail::Utf8(status.config.serverUrl));
			item->setToolTip(4, multistream_dock_detail::Utf8(status.lastError));
			if (id == selected) {
				selectRow = row;
			}
			row++;
		}
		if (selectRow >= 0 && tree->topLevelItemCount() > selectRow) {
			tree->setCurrentItem(tree->topLevelItem(selectRow));
		} else if (tree->topLevelItemCount() > 0 && selected.isEmpty()) {
			tree->setCurrentItem(tree->topLevelItem(0));
		}
		tree->resizeColumnToContents(0);
		tree->resizeColumnToContents(1);
		tree->resizeColumnToContents(2);
		updatingTree = false;
		UpdateButtonState();
	}
};
