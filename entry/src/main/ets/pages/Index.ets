import {
  PhotoPickerComponent,
  PickerController,
  PickerOptions,
  DataType,
  BaseItemInfo,
  ItemInfo,
  PhotoBrowserInfo,
  ItemType,
  ClickType,
  MaxCountType,
  PhotoBrowserRange,
  ReminderMode,
} from '@ohos.file.PhotoPickerComponent';
import photoAccessHelper from '@ohos.file.photoAccessHelper';
import { promptAction } from '@kit.ArkUI';
import { preferences } from '@kit.ArkData';
import { http } from '@kit.NetworkKit';
import { common } from '@kit.AbilityKit';
import { fileIo } from '@kit.CoreFileKit';

@CustomDialog
@Component
struct EndpointDialog {
  @Link endpointUrl: string;
  confirm: (url: string) => void = url => {
  };
  controller?: CustomDialogController;
  private initUrl: string = '';

  aboutToAppear(): void {
    this.initUrl = this.endpointUrl;
  }

  build() {
    Column() {
      Text('设定 Endpoint').fontSize(20).margin({ top: 20, bottom: 20 })
      TextInput({ placeholder: '', text: this.endpointUrl }).height(50).width('85%')
        .onChange((url: string) => {
          this.endpointUrl = url;
        })
      Flex({ justifyContent: FlexAlign.SpaceAround }) {
        Button('取消')
          .onClick(() => {
            if (this.controller != undefined) {
              this.controller.close();
              this.endpointUrl = this.initUrl;
            }
          }).backgroundColor(0xffffff).fontColor(Color.Black)
        Button('确定')
          .onClick(() => {
            if (this.controller != undefined) {
              this.controller.close();
              this.confirm(this.endpointUrl);
            }
          }).backgroundColor(0xffffff).fontColor(Color.Red)
      }.margin({ top: 20, bottom: 20 })
    }.borderRadius(30)
  }
}

@Entry
@Component
struct AlbumUploadPage {
  pickerOptions: PickerOptions = new PickerOptions();
  @State pickerController: PickerController = new PickerController();
  @State selectUris: Array<string> = new Array<string>();
  @State currentUri: string = '';
  @State endpointUrl: string = '';
  @State isBrowserShow: boolean = false;
  @State isUploading: boolean = false;
  dialogController: CustomDialogController | null = new CustomDialogController({
    builder: EndpointDialog({
      endpointUrl: this.endpointUrl,
      confirm: input => {
        this.saveUploadUrl(input);
      },
    }),
    autoCancel: false,
    alignment: DialogAlignment.Center,
    offset: { dx: 0, dy: -20 },
    gridCount: 4,
    customStyle: false,
    cornerRadius: 30,
  })

  aboutToAppear() {
    this.pickerOptions.MIMEType = photoAccessHelper.PhotoViewMIMETypes.IMAGE_TYPE;
    this.pickerOptions.maxSelectNumber = 1;
    this.pickerOptions.maxSelectedReminderMode = ReminderMode.NONE;
    this.pickerOptions.isSearchSupported = true;
    this.pickerOptions.isPhotoTakingSupported = true;
    this.loadUploadUrl().then(url => {
      this.endpointUrl = url;
    })
  }

  aboutToDisappear() {
    this.dialogController = null;
  }

  private toastMessage(msg: string): void {
    promptAction.openToast({
      message: msg,
      duration: 2000
    }).catch(() => {
      console.error("Failed to open toast")
    })
  }

  private onItemClicked(itemInfo: ItemInfo, clickType: ClickType): boolean {
    if (!itemInfo) {
      return false;
    }
    let type: ItemType | undefined = itemInfo.itemType;
    let uri: string | undefined = itemInfo.uri;
    if (type === ItemType.CAMERA) {
      return true;
    } else {
      if (clickType === ClickType.SELECTED) {
        if (uri) {
          this.selectUris.push(uri);
          this.pickerOptions.preselectedUris = [...this.selectUris];
        }
        return true;
      } else {
        if (uri) {
          this.selectUris = this.selectUris.filter((item: string) => {
            return item != uri;
          });
          this.pickerOptions.preselectedUris = [...this.selectUris];
        }
      }
      return true;
    }
  }

  private onEnterPhotoBrowser(photoBrowserInfo: PhotoBrowserInfo): boolean {
    this.isBrowserShow = true;
    return true;
  }

  private onExitPhotoBrowser(photoBrowserInfo: PhotoBrowserInfo): boolean {
    this.isBrowserShow = false;
    return true;
  }

  private onPhotoBrowserChanged(browserItemInfo: BaseItemInfo): boolean {
    this.currentUri = browserItemInfo.uri ?? '';
    return true;
  }

  private onSelectedItemsDeleted(baseItemInfos: Array<BaseItemInfo>): void {
    baseItemInfos.forEach(itemInfo => {
      let uri = itemInfo.uri ?? '';
      this.selectUris = this.selectUris.filter((item: string) => {
        return item != uri;
      });
      this.pickerOptions.preselectedUris = [...this.selectUris];
    });
  }

  private onExceedMaxSelected(exceedMaxCountType: MaxCountType): void {
    this.toastMessage(`最多选择${this.pickerOptions.maxSelectNumber}张图片上传`);
  }

  private async loadUploadUrl(): Promise<string> {
    try {
      let context: Context = this.getUIContext().getHostContext() as common.UIAbilityContext;
      let pref = await preferences.getPreferences(context, 'my_app_pref');
      return await pref.get('upload_url', '') as string;
    } catch (err) {
      console.error('Failed to load upload_url, error: ' + JSON.stringify(err));
      return '';
    }
  }

  private async saveUploadUrl(url: string): Promise<void> {
    try {
      let context: Context = this.getUIContext().getHostContext() as common.UIAbilityContext;
      let pref = await preferences.getPreferences(context, 'my_app_pref');
      await pref.put('upload_url', url);
      await pref.flush();
    } catch (err) {
      console.error('Failed to save upload_url, error: ' + JSON.stringify(err));
    }
  }

  /**
   * @throws BusinessError
   */
  private async readImageUri(uri: string): Promise<ArrayBuffer> {
    const file = fileIo.openSync(uri, fileIo.OpenMode.READ_ONLY);
    const stat = fileIo.statSync(uri);
    const buffer = new ArrayBuffer(stat.size);
    const readLen = fileIo.readSync(file.fd, buffer);
    fileIo.closeSync(file.fd);
    return buffer;
  }

  private async uploadSelected(): Promise<void> {
    if (!this.endpointUrl.startsWith("http://") && !this.endpointUrl.startsWith("https://")) {
      this.toastMessage("Endpoint 格式不正确");
      return;
    }

    if (this.selectUris.length != 1) {
      this.toastMessage("请选择一张图片");
      return;
    }

    let uri = this.selectUris[0];
    let buffer: ArrayBuffer;
    try {
      buffer = await this.readImageUri(uri);
    } catch (e) {
      let error = e as BusinessError;
      this.toastMessage(`Image reading failed due to error code: ${error.code}`);
      return;
    }
    console.debug(`Buffer has length ${buffer.byteLength}}`);

    this.isUploading = true;
    let httpRequest = http.createHttp();
    httpRequest.request(this.endpointUrl, { method: http.RequestMethod.POST, extraData: buffer })
      .catch((e: BusinessError) => {
        this.toastMessage(`HTTP request failed due to error code: ${e.code}`);
      }).finally(() => {
      this.isUploading = false;
    });
  }

  build() {
    Stack() {
      Flex({
        direction: FlexDirection.Column,
        alignItems: ItemAlign.Start
      }) {
        PhotoPickerComponent({
          pickerOptions: this.pickerOptions,
          onItemClicked: (itemInfo: ItemInfo, clickType: ClickType): boolean => this.onItemClicked(itemInfo, clickType),
          onEnterPhotoBrowser: (photoBrowserInfo: PhotoBrowserInfo): boolean => this.onEnterPhotoBrowser(photoBrowserInfo),
          onExitPhotoBrowser: (photoBrowserInfo: PhotoBrowserInfo): boolean => this.onExitPhotoBrowser(photoBrowserInfo),
          onPhotoBrowserChanged: (browserItemInfo: BaseItemInfo): boolean => this.onPhotoBrowserChanged(browserItemInfo),
          onSelectedItemsDeleted: (baseItemInfos: Array<BaseItemInfo>): void => this.onSelectedItemsDeleted(baseItemInfos),
          onExceedMaxSelected: (exceedMaxCountType: MaxCountType): void => this.onExceedMaxSelected(exceedMaxCountType),
          pickerController: this.pickerController,
        })

        if (this.isBrowserShow) {
          Row() {
            ForEach(this.selectUris, (uri: string) => {
              if (uri === this.currentUri) {
                Image(uri)
                  .height(50)
                  .width(50)
                  .onClick(() => {
                  })
                  .borderWidth(1)
                  .borderColor('red')
              } else {
                Image(uri).height(50).width(50).onClick(() => {
                  this.pickerController.setData(DataType.SET_SELECTED_URIS, this.selectUris);
                  this.pickerController.setPhotoBrowserItem(uri, PhotoBrowserRange.ALL);
                })
              }
            }, (uri: string) => JSON.stringify(uri))
          }.alignSelf(ItemAlign.Center).margin(this.selectUris.length ? 10 : 0)
        } else {
          Row() {
            Button('上传')
              .width('33%')
              .alignSelf(ItemAlign.Center)
              .height('100%')
              .margin({ left: 10, right: 10 })
              .onClick(() => this.uploadSelected())
              .enabled(!this.isUploading)
            Button('设定 Endpoint')
              .width('33%')
              .alignSelf(ItemAlign.Center)
              .height('100%')
              .margin({ left: 10, right: 10 })
              .onClick(() => {
                if (this.dialogController != null) {
                  this.dialogController.open();
                }
              })
              .enabled(!this.isUploading)
          }
          .width("100%")
          .height("5%")
          .alignItems(VerticalAlign.Center)
          .justifyContent(FlexAlign.Center)
          .margin(10)
        }
      }

      if (this.isUploading) {
        Column() {
          LoadingProgress()
            .color(Color.Blue)
            .width(50)
            .height(50)
          Text('上传中...')
            .fontColor(Color.Black)
            .fontSize(14)
            .margin({ top: 12 })
        }
        .width('100%')
        .height('100%')
        .backgroundColor('rgba(0, 0, 0, 0.1)')
        .justifyContent(FlexAlign.Center)
        .onClick(() => {
        })
      }
    }
  }
}