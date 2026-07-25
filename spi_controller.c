#include<linux/module.h>
#include<linux/platform_device.h>
#include<linux/spi/spi.h>
#include<linux/of.h>
#include<linux/io.h>

struct my_spi { //this is the spi controllers private data
	void __iomem *regs;
	struct clk *clk;
	int irq;};

static int my_spi_probe(struct platform_device *pdev)
{
	struct spi_controller* ctlr;//generic spi controller obj for linux to identify/know about the spi controller 
//Linux SPI Core
     //   │
      //  ▼
//spi_controller
	struct my_spi *ms;//spicontroller specific private data

	ctlr = spi_alloc_host(&pdev->dev,sizeof(struct my_spi));//this allocates one block of memory for 2 objects
//+----------------------------------+
//| struct spi_controller            |
//+----------------------------------+
//| struct my_spi                    |
//+----------------------------------+
//ctlr stores generic SPI controller information required by the SPI framework, 
//while ms stores hardware-specific information required only by this controller driver.

	if(!ctlr)
		return -ENOMEM;

	ms = spi_controller_get_devdata(ctlr); // this simply returns tne struct spi object from ctlr now ms is the private data for the spi controller
	

        struct resource *res;

	//struct resource tells the driver where the SPI controller's hardware registers are physically located in memory

	res = platform_get_resource(pdev, IORESOURCE_MEM,0);//It retrieves the hardware resource (such as the register memory region) described in the Device Tree. The returned struct resource contains the physical start address, end address, and type of the resource.
							   
//SPI Controller Hardware (BCM2835)

//+-------------------------+
//| Control Register        |
//| Status Register         |
//| Clock Register          |
//| TX FIFO                 |
//| RX FIFO                 |
//+-------------------------+
//Physical Address:
//0x7E204000

	if(!res)
		return -ENODEV;

	ms->regs = ioremap(res->start, resource_size(res));

	ms->clk = clk_get(&pdev->dev, NULL);//just asking the clk
	//ms->clk is of type struct clk*linux has many clocks by passing &pdev->dev we are asking clk for this device 

	if(IS_ERR(ms->clk))
		return PTR_ERR(ms->clk);

	int ret;

	ret = clk_prepare_enable(ms->clk);// to turn on the clk

/******************************************************************/
         	//spi_controller configuration 
/******************************************************************/

	ctlr->mode_bits = SPI_CPOL | SPI_CPHA;

	return 0;

}

struct int my_spi_remove(struct platform_device *pdev){
	return 0;}

static const struct of_device_id my_spi_of_match[] = {
	{.compatible = "mycompany,my-spi",},
	{ }
};

MODULE_DEVICE_TABLE(of, my_spi_of_match);

static struct platform_driver my_spi_driver = { // this spi controller is available in pi4 soc connected using platform bus
	.probe = my_spi_probe,
	.remove = my_spi_remove,
	.driver = {
		.name = "my_spi",
		.of_match_table = my_spi_of_match,},
};

module_platform_driver(my_spi_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Janakiraman");
MODULE_DESCRIPTION("SIMPLE SPI CONTROLLER DRIVER");
