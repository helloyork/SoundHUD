// The devices Windows offers for playing and for recording: which there are, which one is the default, when
// that changes, and making another one the default.
//
// The calls that ask the audio service take milliseconds and belong in RunInBackground. For a list
// that stays right by itself, keep an OutputWatch or an InputWatch for as long as something shows it.
//
// Reading about a recording device records nothing: only capture.h and listen.h open one. A SoundHUD that runs for a
// check finds no recording device here but those it was told to use (core/reach.h), as if there were no others.
#pragma once

#include <windows.h>
#include <mmdeviceapi.h>
#include <propsys.h>
#include <wrl/client.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace soundhud::audio {

// What a device is, as far as its driver says: enough for a picture of it.
enum class DeviceForm {
    Speakers, Headphones, Headset, Display, Digital, Other,
    Microphone, LineIn, OtherInput,  // these three only record; a headset and a digital connection may do either
};

// Windows keeps a default device for each of three roles. Its settings set the first two together
// ("default device") and the third apart ("default communication device").
enum Role : unsigned {
    kConsole = 1,
    kMultimedia = 2,
    kCommunications = 4,
    kAllRoles = kConsole | kMultimedia | kCommunications,
};

// One device for playing or one for recording. A headset is two: each has its own id.
struct Device {
    // What settings.json and state.json hold. The same across restarts and replugging as a rule, but not always: the same device
    // gets another one at another USB socket, with another driver, and some virtual ones at any restart. See Meant.
    std::wstring id;
    std::wstring name;     // "Speakers", "Microphone": the part that people can change in Windows' settings
    std::wstring adapter;  // 「Realtek(R) Audio」: what it is plugged into
    DeviceForm form = DeviceForm::Other;
    unsigned roles = 0;    // Role bits it is the default for
    // What it is connected by, as Windows calls it: "USB", "HDAUDIO" (on the mainboard, and displays), "BTHENUM" and others
    // that begin with BTH (Bluetooth), "ROOT" (a program that says it is a device). Empty when Windows does not say.
    std::wstring bus;

    // Where sound goes that no program has sent anywhere else, or comes from when none has chosen.
    bool IsDefault() const { return (roles & kConsole) != 0; }
    bool operator==(const Device&) const = default;
};
using DeviceList = std::vector<Device>;

// Which of the two a function takes or gives is in its name.
using OutputDevice = Device;
using OutputList = DeviceList;
using InputDevice = Device;
using InputList = DeviceList;

// "Speakers (Realtek(R) Audio)", as Windows writes it.
std::wstring FullName(const OutputDevice& device);

// What a device is called, in two parts. Where Windows writes "Speakers (Realtek(R) Audio)", what people know it by is in
// the brackets.
struct OutputLabel {
    std::wstring name;  // what it is plugged into; for a display, the display's own name
    std::wstring kind;  // what Windows calls the connection, or "Display"; empty when there is nothing more to say
    bool operator==(const OutputLabel&) const = default;
};
// Without the number Windows puts before a device it has met at another socket (「3- Gaming Headset」) and whatever else can be
// done without; but no two devices in `all` get the same label. `device` need not be in it.
OutputLabel LabelOutput(const OutputDevice& device, const OutputList& all);
// The same in one line: the name, or whatever tells it from the others when another one has that name too.
std::wstring OutputName(const OutputDevice& device, const OutputList& all);
// The same for recording devices: "WH-1000XM5" for "Microphone (2- WH-1000XM5)".
inline OutputLabel LabelInput(const InputDevice& device, const InputList& all) { return LabelOutput(device, all); }
inline std::wstring InputName(const InputDevice& device, const InputList& all) { return OutputName(device, all); }

// The device that is meant by an id on record and the name it had then (OutputName or InputName): the one with this id, or
// else the only one that is called so now. Null when there is none, or more than one. `all` are those of its direction. Of two
// headsets of the same kind that were both there, "2- X" is not taken for "X"; but when "X" is the one that is away, the
// other is called "X" as well as long as it is alone, and nothing tells that from the same one at another socket.
const Device* Meant(const std::wstring& id, const std::wstring& name, const DeviceList& all);

// The glyph for a device in Segoe Fluent Icons and Segoe MDL2 Assets alike.
wchar_t Glyph(DeviceForm form);
// What the properties of a device say it is.
DeviceForm ReadForm(IPropertyStore* props, EDataFlow flow = eRender);

// The order devices are listed and gone through in: by name, then adapter, then id. It depends on
// nothing but the devices themselves, so it is the same each time, whichever is the default, and a
// device that comes or goes does not change the places of the others among themselves.
bool ComesBefore(const OutputDevice& a, const OutputDevice& b);

// The devices that are plugged in and enabled, in that order. Empty when there are none or the audio
// service does not answer. Blocks for a few milliseconds; COM must be initialised.
OutputList ListOutputs();
InputList ListInputs();
// One device by its id, also while it is unplugged or disabled, with no roles. Nothing if Windows does not know it any more.
// Blocks like the above.
std::optional<OutputDevice> FindOutput(const std::wstring& id);

struct SwitchResult {
    unsigned roles = 0;  // the roles the device is the default for now, read back from the system
    HRESULT error = S_OK;  // the first failure met on the way, if any
    bool Ok() const { return roles == kAllRoles; }
};

// Makes the device the default for the roles given and reads back what came of it. Blocks: usually for
// some tens of milliseconds, for a second when the system accepts the call and then does nothing.
SwitchResult SetDefaultOutput(const std::wstring& id, unsigned roles = kAllRoles);
// The same for recording. The id of anything but a recording device is refused.
SwitchResult SetDefaultInput(const std::wstring& id, unsigned roles = kAllRoles);

// In a SoundHUD that knows only some of the recording devices, the first of them is the default wherever the real one is not
// among them: as it would be if there were no others.
void StandIn(InputList& list);

// The recording device with this id, or the default one for `role` when it is empty, and its id. Fails with
// ERROR_NOT_FOUND when it is not there: also when Windows only remembers it, when it is not for recording, and when this
// SoundHUD may not know of it. Blocks like ListInputs.
HRESULT FindInput(const std::wstring& id, ERole role, Microsoft::WRL::ComPtr<IMMDevice>* device, std::wstring* found);

// The list of devices, kept current. `changed` gets the whole list on the UI thread: first as soon as
// it has been read, then whenever a device comes or goes, is renamed, or becomes the default. Nothing
// waits for anything: making one and destroying one return at once, and nothing is called after that.
// Make it, and destroy it, on the UI thread; destroying it from inside `changed` is fine.
class DeviceWatch {
public:
    DeviceWatch(EDataFlow flow, std::function<void(const DeviceList&)> changed);
    ~DeviceWatch();
    DeviceWatch(const DeviceWatch&) = delete;
    DeviceWatch& operator=(const DeviceWatch&) = delete;

private:
    struct State;
    std::shared_ptr<State> state_;
};
class OutputWatch : public DeviceWatch {
public:
    explicit OutputWatch(std::function<void(const OutputList&)> changed) : DeviceWatch(eRender, std::move(changed)) {}
};
class InputWatch : public DeviceWatch {
public:
    explicit InputWatch(std::function<void(const InputList&)> changed) : DeviceWatch(eCapture, std::move(changed)) {}
};

// What the system tells about devices, raw, for the classes in this directory. `changed` is
// called on a thread of the system's, several times for one change, and may do nothing that waits.
// Register and destroy it in the background, and never from inside `changed`.
class DeviceEvents {
public:
    // List: a device came, went or was renamed, or is the default for another role; Windows does not say whether it
    // plays or records. Default: the default for kConsole is another, among those of `flow`.
    enum class What { List, Default };
    static std::unique_ptr<DeviceEvents> Register(std::function<void(What)> changed, EDataFlow flow = eRender);
    ~DeviceEvents();

private:
    DeviceEvents() = default;
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> devices_;
    Microsoft::WRL::ComPtr<IMMNotificationClient> client_;
};

}  // namespace soundhud::audio
